// Host tests for the ESPN parser and game logic. Build with `make` in tests/.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <memory>
#include <string>
#include <vector>

#include "auto_update.h"
#include "night.h"
#include "badge.h"
#include "best_game.h"
#include "big_board.h"
#include "captive.h"
#include "countdown.h"
#include "demo.h"
#include "espn_parse.h"
#include "espn_parse_impl.h"
#include "favorites.h"
#include "gzip_stream.h"
#include "game_leaders.h"
#include "game_viz.h"
#include "story_rows.h"
#include "guard.h"
#include "ha_events.h"
#include "health.h"
#include "hook.h"
#include "line_score.h"
#include "live_scan.h"
#include "logo_lru.h"
#include "mac.h"
#include "media_lib.h"
#include "message.h"
#include "news.h"
#include "season.h"
#include "weather.h"
#include "offseason.h"
#include "panel_text.h"
#include "playlists.h"
#include "recap.h"
#include "records.h"
#include "regulatory.h"
#include "score_log.h"
#include "set_request.h"
#include "last_live.h"
#include "poll_timing.h"
#include "prefs_sync.h"
#include "settings_change.h"
#include "startup.h"
#include "timezones.h"
#include "wake.h"
#include "update_nudge.h"
#include "wifi_history.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

#define CHECK_EQ(a, b)                                                         \
  do {                                                                         \
    checks++;                                                                  \
    auto va = (a);                                                             \
    auto vb = (b);                                                             \
    if (!(va == vb)) {                                                         \
      failures++;                                                              \
      std::ostringstream os;                                                   \
      os << va << " != " << vb;                                                \
      printf("FAIL %s:%d: %s: %s\n", __FILE__, __LINE__, #a, os.str().c_str()); \
    }                                                                          \
  } while (0)

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// Fixture facts (recorded 2026-09-05, see fixtures/README.md)
static const char *kLiveEvent = "401858433";  // BOIS @ ORE, 15:00 4th, ORE ball
static const char *kPostEvent = "401858432";  // BALL @ OSU, Final 3-56
static const char *kNflEvent = "401872656";   // SEA vs NE, 9/9 8:20 PM EDT
static const uint32_t kBoise = 68, kOregon = 2483, kBallState = 2050, kOhioState = 194, kSeahawks = 26, kPatriots = 17;

static void test_urls() {
  CHECK_EQ(team_url(League::NFL, 6), std::string("https://site.api.espn.com/apis/site/v2/sports/football/nfl/teams/6"));
  // Monday night kickoff 00:20Z on 9/15 is still 9/14 in the US
  CHECK_EQ(scoreboard_url(League::NFL, 0, parse_iso8601_z("2026-09-15T00:20Z")), std::string("https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard?dates=20260914"));
  // 2026-09-05T19:30Z is Sep 5 in the US; 2026-09-06T02:00Z is still Sep 5 Eastern
  CHECK_EQ(scoreboard_url(League::NCAA, 1, parse_iso8601_z("2026-09-05T19:30Z")),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/college-football/scoreboard?groups=1&dates=20260905"));
  CHECK_EQ(scoreboard_url(League::NCAA, 9, parse_iso8601_z("2026-09-06T02:00Z")),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/college-football/scoreboard?groups=9&dates=20260905"));
  CHECK_EQ(event_url(League::NFL, "401872999"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard/401872999"));
  CHECK_EQ(event_url(League::NCAA, "401871053"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/college-football/scoreboard/401871053"));
  CHECK_EQ(dark_logo("https://a.espncdn.com/i/teamlogos/ncaa/500/68.png"), std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/68.png&w=64&h=64"));
  CHECK_EQ(dark_logo("https://a.espncdn.com/i/teamlogos/nfl/500/scoreboard/sea.png"), std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nfl/500-dark/scoreboard/sea.png&w=64&h=64"));
  CHECK_EQ(team_logo_url(League::NFL, 6, "DAL"), std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nfl/500-dark/scoreboard/dal.png&w=64&h=64"));
  CHECK_EQ(team_logo_url(League::NCAA, 228, "CLEM"), std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/228.png&w=64&h=64"));
  // A small school's logo has an address of its own (JUS at GCU, 12/29/2026: 260 KB at full size).
  CHECK_EQ(dark_logo("https://a.espncdn.com/guid/593f7eb2-a40e-34c5-9f07-a4e8d4da61b7/logos/default.png"),
           std::string("https://a.espncdn.com/combiner/i?img=/guid/593f7eb2-a40e-34c5-9f07-a4e8d4da61b7/logos/"
                       "default-dark.png&w=64&h=64"));
  CHECK_EQ(dark_logo(""), std::string(""));
  CHECK_EQ(dark_logo(nullptr), std::string(""));
  CHECK_EQ(dark_logo("https://example.com/500/a.png"), std::string("https://example.com/500-dark/a.png"));
  CHECK_EQ(dark_logo("https://example.com/500/i/teamlogos/nfl/500/dal.png"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nfl/500/dal.png&w=64&h=64"));
  // The bench's unreachable root reaches every URL, and the default comes back
  set_site_root("https://bench.invalid/sports/");
  CHECK_EQ(team_url(League::NFL, 6), std::string("https://bench.invalid/sports/football/nfl/teams/6"));
  set_site_root("https://site.api.espn.com/apis/site/v2/sports/");
  CHECK_EQ(team_url(League::NFL, 6), std::string("https://site.api.espn.com/apis/site/v2/sports/football/nfl/teams/6"));
}

static void test_iso() {
  CHECK_EQ(parse_iso8601_z("1970-01-01T00:00Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2026-09-05T19:30Z"), (int64_t) 1788636600);
  CHECK_EQ(parse_iso8601_z("2026-09-10T00:20:00Z"), (int64_t) 1788999600);
  CHECK_EQ(parse_iso8601_z("garbage"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z(nullptr), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z(""), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2026-09-05T19"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2026-09-05T19:30:"), (int64_t) 1788636600);
  CHECK_EQ(parse_iso8601_z("2026- 9-05T19:30Z"), (int64_t) 0);  // digits only, no space or sign
  CHECK_EQ(parse_iso8601_z("2026-+9-05T19:30Z"), (int64_t) 0);
  int counts[3] = {-1, -1, -1};
  CHECK_EQ(scan_counts("10-2", "333", "--", counts), 2);
  CHECK(counts[0] == 10 && counts[1] == 2 && counts[2] == -1);
  CHECK_EQ(scan_counts("1000-2-1", "333", "--", counts), 1);
  CHECK_EQ(scan_counts("", "333", "--", counts), 0);
  uint8_t mac[6] = {};
  CHECK_EQ(read_mac("a8:BB:50:0c:de:Ff", mac), 6);
  const uint8_t want_mac[6] = {0xa8, 0xbb, 0x50, 0x0c, 0xde, 0xff};
  CHECK(memcmp(mac, want_mac, 6) == 0);
  CHECK_EQ(read_mac("", mac), 0);
  CHECK_EQ(read_mac("a8:bb:5", mac), 2);
  CHECK_EQ(read_mac("a8-bb-50-0c-de-ff", mac), 1);
  CHECK_EQ(read_mac("a8:bb:50:0c:de:zz", mac), 5);
  // HTTP Date headers, as ESPN sends them.
  CHECK_EQ(parse_http_date("Sat, 17 Oct 2026 23:39:29 GMT"), (int64_t) 1792280369);
  CHECK_EQ(parse_http_date("Sat, 05 Sep 2026 19:30:00 GMT"), (int64_t) 1788636600);
  CHECK_EQ(parse_http_date("Sun, 01 Mar 2048 00:00:00 GMT"), (int64_t) 2466633600);
  CHECK_EQ(parse_http_date(""), (int64_t) 0);
  CHECK_EQ(parse_http_date("Sat, 17 Oct 2026 23:39:29 UTC"), (int64_t) 0);
  CHECK_EQ(parse_http_date("Sat, 17 Okt 2026 23:39:29 GMT"), (int64_t) 0);
  CHECK_EQ(parse_http_date("Sat, 7 Oct 2026 23:39:29 GMT"), (int64_t) 0);
  CHECK_EQ(parse_http_date("Sat, 17 Oct 2026 24:39:29 GMT"), (int64_t) 0);
  CHECK_EQ(parse_http_date("Sat, 17 Oct 2O26 23:39:29 GMT"), (int64_t) 0);
  CHECK_EQ(parse_http_date("Thu, 01 Jan 1970 00:00:00 GMT"), (int64_t) 0);  // outside 2020 to 2099
  CHECK_EQ(parse_http_date("Saturday, 17-Oct-26 23:39:29 GMT"), (int64_t) 0);
  CHECK_EQ(parse_http_date("Sat Oct 17 23:39:29 2026"), (int64_t) 0);
  // Fields too long or out of range read as no date instead of overflowing
  // (found by fuzz_espn).
  CHECK_EQ(parse_iso8601_z("2026-10-17T999999999:00Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2026-999999999-17T19:30Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2026-10-2147483647T19:30Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2026-10-17T19:999999999Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2147483647-10-17T19:30Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2026-13-01T19:30Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2026-10-17T24:00Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("2026-10-17T-1:00Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("1969-12-31T23:59Z"), (int64_t) 0);
  CHECK_EQ(parse_iso8601_z("9999-12-31T23:59:59Z"), (int64_t) 253402300799);
}

static void test_team_parse() {
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_ncaa_bc.json"), s));
  CHECK(s.valid);
  CHECK_EQ(s.event_id, std::string("401856777"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-09-05T19:30Z"));
  CHECK_EQ(s.group, (uint32_t) 1);
  CHECK_EQ(s.team_color, std::string("8c2232"));
  CHECK_EQ(s.team_record, std::string("0-0"));
  CHECK_EQ(s.opp_id, (uint32_t) 2132);  // Cincinnati, the other side of the next game
  CHECK_EQ(s.opp_abbr, std::string("CIN"));

  Schedule d;
  CHECK(parse_team_str(slurp("fixtures/team_nfl_dal.json"), d));
  CHECK_EQ(d.event_id, std::string("401872930"));
  CHECK_EQ(d.team_color, std::string("002a5c"));
  CHECK_EQ(d.team_record, std::string("2-1"));
  CHECK_EQ(d.opp_id, (uint32_t) 19);
  CHECK_EQ(d.opp_abbr, std::string("NYG"));
  CHECK_EQ((int) d.home, 0);  // at the Giants
  CHECK(!d.neutral);

  // A bowl (Virginia in the Pinstripe Bowl, read 12/11): ESPN lists Virginia
  // away, at a neutral site (test_set.cpp has what You're all set says).
  Schedule uva;
  CHECK(parse_team_str(slurp("fixtures/team_ncaa_uva_bowl.json"), uva));
  CHECK_EQ(uva.opp_abbr, std::string("NU"));
  CHECK_EQ((int) uva.home, 0);
  CHECK(uva.neutral);

  // No next game: no opponent.
  Schedule none;
  CHECK(parse_team_str(R"({"team":{"id":"6","color":"002a5c","nextEvent":[]}})", none));
  CHECK(none.event_id.empty());
  CHECK_EQ(none.opp_id, (uint32_t) 0);
  CHECK_EQ((int) none.home, -1);

  Schedule bad;
  CHECK(!parse_team_str("{not json", bad));
  CHECK(!bad.valid);
}

static void test_scoreboard_live() {
  std::string json = slurp("fixtures/scoreboard_ncaa_live.json");
  GameSnapshot s;
  CHECK(parse_scoreboard_str(json, kLiveEvent, kBoise, s));
  CHECK(s.valid);
  CHECK(s.state == GameState::IN);
  CHECK_EQ(s.team_abbr, std::string("BOIS"));
  CHECK_EQ(s.opp_abbr, std::string("ORE"));
  CHECK_EQ(s.team_id, kBoise);
  CHECK_EQ(s.opp_id, kOregon);
  CHECK_EQ(s.team_score, 24);
  CHECK_EQ(s.opp_score, 24);
  CHECK_EQ(s.possession, 2);  // Oregon has the ball
  CHECK_EQ(s.team_timeouts, 1);
  CHECK_EQ(s.opp_timeouts, 1);
  CHECK_EQ(s.down_distance, std::string("3rd & 10 at BOIS 25"));
  CHECK_EQ(s.short_down_distance, std::string("3rd & 10"));
  CHECK(!s.is_red_zone);
  CHECK_EQ(s.short_detail, std::string("15:00 - 4th"));
  CHECK_EQ(s.period, 4);
  CHECK_EQ(s.team_color, std::string("0033a0"));
  CHECK_EQ(s.opp_color, std::string("00934b"));
  CHECK_EQ(s.team_logo, std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/68.png&w=64&h=64"));
  CHECK_EQ(s.opp_logo, std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/2483.png&w=64&h=64"));
  CHECK_EQ(team_logo_url(League::NCAA, s.team_id, "BOIS"), s.team_logo);
  CHECK_EQ(team_logo_url(League::NCAA, s.opp_id, s.opp_abbr.c_str()), s.opp_logo);
  CHECK(s.last_play.rfind("End of 3rd quarter", 0) == 0);
  CHECK(!s.completed);

  // The drive comes with a touchdown or field goal only: TEX's field goal
  // carries it, ME @ APP's rushing touchdown too, the failed two-point try
  // after FUR's touchdown (scoreValue 0) doesn't.
  GameSnapshot fg;
  CHECK(parse_scoreboard_str(json, "401856667", 251, fg));
  CHECK_EQ(fg.drive, std::string("12 plays, 50 yards, 5:48"));
  CHECK_EQ((int) fg.team_win_pct, 99);  // 0.999 home, never 100
  GameSnapshot td;
  CHECK(parse_scoreboard_str(json, "401866627", 2026, td));
  CHECK_EQ(td.drive, std::string("3 plays, 68 yards, 1:16"));
  GameSnapshot two;
  CHECK(parse_scoreboard_str(json, "401856666", 231, two));
  CHECK(two.drive.empty());
  CHECK_EQ((int) two.team_win_pct, -1);  // no probability on that play

  // Same event from Oregon's side flips everything
  GameSnapshot o;
  CHECK(parse_scoreboard_str(json, kLiveEvent, kOregon, o));
  CHECK_EQ(o.team_abbr, std::string("ORE"));
  CHECK_EQ(o.possession, 1);

  // Event present but we are not in it
  GameSnapshot x;
  CHECK(!parse_scoreboard_str(json, kLiveEvent, kSeahawks, x));
  // Event missing
  CHECK(!parse_scoreboard_str(json, "1", kBoise, x));
}

// Control characters in ESPN's texts are read as spaces, so the state the
// device page reads is JSON (RFC 8259 allows none unescaped in a string).
static void test_control_characters() {
  JsonDocument ev;
  CHECK(!deserializeJson(ev, slurp("fixtures/event_nfl_super_bowl.json")));
  JsonObject comp = ev["competitions"][0];
  comp["venue"]["fullName"] = "Ball\vArena";
  comp["broadcasts"][0]["names"][0] = "FOX\x01Sports";
  comp["notes"][0]["headline"] = "Super\x1f\x42owl\x0bLX";
  comp["odds"][0]["details"] = "SEA\x7f-3\t";
  ev["status"]["type"]["shortDetail"] = "Final\nMontr\xC3\xA9\x61l";
  std::string json;
  serializeJson(ev, json);

  // As ESPN would send it, valid JSON: the ones ArduinoJson wrote raw, escaped
  std::string sent;
  int escaped = 0;
  for (unsigned char c : json) {
    if (c >= 0x20) {
      sent += (char) c;
      continue;
    }
    char u[8];
    snprintf(u, sizeof(u), "\\u%04x", c);
    sent += u;
    escaped++;
  }
  CHECK_EQ(escaped, 4);
  GameSnapshot s;
  CHECK(parse_event_str(sent, Sport::FOOTBALL, 26, s, "401772988"));
  CHECK_EQ(s.venue, std::string("Ball Arena"));
  CHECK_EQ(s.tv, std::string("FOX Sports"));
  CHECK_EQ(s.game_name, std::string("Super Bowl LX"));
  CHECK_EQ(s.odds, std::string("SEA -3 "));
  CHECK_EQ(s.short_detail, std::string("Final Montr\xC3\xA9\x61l"));  // letters past ASCII stay

  JsonDocument state;
  state["venue"] = s.venue;
  state["tv"] = s.tv;
  state["gn"] = s.game_name;
  state["odds"] = s.odds;
  state["detail"] = s.short_detail;
  std::string out;
  serializeJson(state, out);
  CHECK(std::none_of(out.begin(), out.end(), [](unsigned char c) { return c < 0x20; }));
}

// The single-game document (event_url), recorded 2026-10-13 during FIU @ JXST.
static void test_event_live() {
  std::string json = slurp("fixtures/event_ncaa_live.json");
  GameSnapshot s;
  CHECK(parse_event_str(json, Sport::FOOTBALL, 2229, s, "401871053"));  // FIU's side
  CHECK(s.valid);
  CHECK(s.state == GameState::IN);
  CHECK_EQ(s.team_abbr, std::string("FIU"));
  CHECK_EQ(s.opp_abbr, std::string("JXST"));
  CHECK_EQ(s.team_score, 24);
  CHECK_EQ(s.opp_score, 27);
  CHECK_EQ(s.possession, 1);  // FIU has the ball
  CHECK_EQ(s.team_timeouts, 0);
  CHECK_EQ(s.opp_timeouts, 1);
  CHECK_EQ(s.down_distance, std::string("3rd & 4 at FIU 31"));
  CHECK_EQ(s.short_detail, std::string("0:33 - 4th"));
  CHECK_EQ(s.team_record, std::string("3-2"));
  CHECK_EQ(s.tv, std::string("ESPNU"));
  CHECK_EQ(s.venue, std::string("AmFirst Stadium"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-10-14T00:00Z"));
  CHECK(s.last_play.find("J.Kohl pass complete") != std::string::npos);
  // JXST is home at 0.9567; a plain catch doesn't repeat its drive.
  CHECK_EQ((int) s.team_win_pct, 4);
  CHECK_EQ(win_chance(s), std::string("JXST 96% to win"));
  CHECK(s.drive.empty());

  // A score past int's range is held at 999 and a negative one at 0, and a
  // win probability outside 0 to 1 is dropped: no undefined casts.
  auto swap = [](std::string j, const std::string &from, const std::string &to) {
    size_t at = j.find(from);
    CHECK(at != std::string::npos);
    if (at != std::string::npos)
      j.replace(at, from.size(), to);
    return j;
  };
  std::string wild = swap(swap(swap(json, "\"score\":\"24\"", "\"score\":\"99999999999999999999\""), "\"score\":\"27\"",
                                 "\"score\":\"-5\""),
                            "\"awayWinPercentage\":0.043300000000000005", "\"awayWinPercentage\":1e30");
  GameSnapshot w;
  CHECK(parse_event_str(wild, Sport::FOOTBALL, 2229, w, "401871053"));
  CHECK_EQ(w.team_score, 999);
  CHECK_EQ(w.opp_score, 0);
  CHECK_EQ((int) w.team_win_pct, -1);
  wild = swap(json, "\"awayWinPercentage\":0.043300000000000005", "\"awayWinPercentage\":-1e30");
  CHECK(parse_event_str(wild, Sport::FOOTBALL, 2229, w, "401871053"));
  CHECK_EQ((int) w.team_win_pct, -1);
  wild = swap(json, "\"score\":\"24\"", "\"score\":24");  // a number, not a string
  CHECK(parse_event_str(wild, Sport::FOOTBALL, 2229, w, "401871053"));
  CHECK_EQ(w.team_score, 24);

  GameSnapshot x;
  CHECK(!parse_event_str(json, Sport::FOOTBALL, kSeahawks, x, "401871053"));  // not our game
  CHECK(!parse_event_str(json, Sport::FOOTBALL, 2229, x, "401871054"));       // some other event
  CHECK(!parse_event_str("{\"code\":404,\"message\":\"No event found\"}", Sport::FOOTBALL, 2229, x, "401871053"));
  CHECK(!parse_event_str("{not json", Sport::FOOTBALL, 2229, x, "401871053"));

  GameSnapshot chi;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_pre.json"), Sport::FOOTBALL, 3, chi, "401872999"));
  CHECK(chi.state == GameState::PRE);
  CHECK_EQ(chi.opp_abbr, std::string("ATL"));
  CHECK_EQ(chi.odds, std::string("CHI -3"));
  CHECK_EQ(chi.over_under, std::string("49.5"));
  CHECK_EQ(chi.tv, std::string("Fox"));

  GameSnapshot sea;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_super_bowl.json"), Sport::FOOTBALL, 26, sea, "401772988"));
  CHECK(sea.completed);
  CHECK(sea.team_winner);
  CHECK_EQ(sea.game_name, std::string("Super Bowl LX"));

  CHECK(!chi.neutral_site);

  // A bowl at a neutral site, where ESPN lists our team as the away side:
  // the countdown and the clock's Next line say "vs", not "at".
  GameSnapshot uva;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_bowl_pre.json"), Sport::FOOTBALL, 258, uva, "401874417"));
  CHECK(uva.state == GameState::PRE);
  CHECK(!uva.team_home);
  CHECK(uva.neutral_site);
  CHECK_EQ(matchup_line(uva.team_abbr, uva.opp_abbr, uva.team_home, uva.neutral_site), std::string("UVA vs NU"));
  GameSnapshot nu;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_bowl_pre.json"), Sport::FOOTBALL, 77, nu, "401874417"));
  CHECK(nu.team_home);
  CHECK(nu.neutral_site);
  CHECK_EQ(matchup_line(nu.team_abbr, nu.opp_abbr, nu.team_home, nu.neutral_site), std::string("NU vs UVA"));

  // Records and season leaders for the pre-game ticker, from both sides of one game
  GameSnapshot dal;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_pre_dal.json"), Sport::FOOTBALL, 6, dal, "401873007"));
  CHECK(dal.state == GameState::PRE);
  CHECK_EQ(dal.team_record, std::string("2-3"));
  CHECK_EQ(dal.opp_record, std::string("3-2"));
  CHECK_EQ(dal.team_leader, std::string("Prescott 1,381 yds 9 TD"));
  CHECK_EQ(dal.opp_leader, std::string("Love 1,408 yds 10 TD"));
  // A 128-wide board shows the records under the logos; one 64-wide panel
  // has no room, so its ticker carries them
  TickerOptions wide;
  CHECK_EQ(status_text(dal, wide, "Sun 7:20 PM"),
           std::string("Week 6 | Sun 7:20 PM | GB -1.5 | O/U 53.5 | NBC | Prescott 1,381 yds 9 TD | "
                       "Love 1,408 yds 10 TD | 56F Clear at Lambeau Field"));
  TickerOptions narrow;
  narrow.records = true;
  CHECK_EQ(status_text(dal, narrow, "Sun 7:20 PM"),
           std::string("Week 6 | Sun 7:20 PM | DAL 2-3, GB 3-2 | GB -1.5 | O/U 53.5 | NBC | "
                       "Prescott 1,381 yds 9 TD | Love 1,408 yds 10 TD | 56F Clear at Lambeau Field"));
  TickerOptions no_leaders = narrow;
  no_leaders.leaders = false;
  CHECK_EQ(status_text(dal, no_leaders, "Sun 7:20 PM"),
           std::string("Week 6 | Sun 7:20 PM | DAL 2-3, GB 3-2 | GB -1.5 | O/U 53.5 | NBC | "
                       "56F Clear at Lambeau Field"));
  GameSnapshot gb;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_pre_dal.json"), Sport::FOOTBALL, 9, gb, "401873007"));
  CHECK_EQ(gb.team_leader, std::string("Love 1,408 yds 10 TD"));
  CHECK_EQ(gb.opp_leader, std::string("Prescott 1,381 yds 9 TD"));
  // A passing line with no touchdowns ("42/64, 409 YDS, 3 INT")
  CHECK_EQ(chi.team_leader, std::string("Bagent 409 yds"));
  CHECK_EQ(chi.opp_leader, std::string("Penix Jr. 719 yds 3 TD"));
}

static void test_nfl_overtime() {
  // NFL games that went to overtime, recorded from the single-event
  // endpoint after the fact (see fixtures/README.md). Before these, NFL
  // overtime was only covered by hand-built snapshots: the OT finals in
  // the fixtures were basketball, hockey and college football.
  GameSnapshot dal;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_ot.json"), Sport::FOOTBALL, 6, dal, "401772834"));
  CHECK(dal.state == GameState::POST);
  CHECK(dal.completed);
  CHECK_EQ(dal.period, 5);
  CHECK_EQ(dal.short_detail, std::string("Final/OT"));
  CHECK(in_overtime(League::NFL, dal.period));
  CHECK(dal.team_winner);
  CHECK_EQ(dal.team_score, 40);
  CHECK_EQ(dal.opp_score, 37);
  CHECK_EQ(dal.opp_abbr, std::string("NYG"));
  // The ticker calls a completed football final just "Final" (pinned in
  // test_status_text); the "Final/OT" detail itself is on the snapshot
  // above and is what the panel's own detail line shows.
  TickerOptions o;
  CHECK_EQ(status_text(dal, o, ""), std::string("Final | DAL 1-1 | NYG 0-2"));

  // The 2025 Packers-Cowboys tie: overtime ran out with no winner, so
  // neither side is flagged the winner and the scores stay level.
  GameSnapshot gb;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_ot_tie.json"), Sport::FOOTBALL, 9, gb, "401772921"));
  CHECK(gb.state == GameState::POST);
  CHECK(gb.completed);
  CHECK_EQ(gb.period, 5);
  CHECK_EQ(gb.short_detail, std::string("Final/OT"));
  CHECK(!gb.team_winner);
  CHECK_EQ(gb.team_score, 40);
  CHECK_EQ(gb.opp_score, 40);
  CHECK_EQ(gb.opp_abbr, std::string("DAL"));
  // Both records carry the tie in the third column.
  CHECK_EQ(status_text(gb, o, ""), std::string("Final | GB 2-1-1 | DAL 1-2-1"));
}

static bool same_snapshot(const GameSnapshot &a, const GameSnapshot &b) {
  return a.valid == b.valid && a.state == b.state && a.event_id == b.event_id && a.kickoff_epoch == b.kickoff_epoch &&
         a.completed == b.completed && a.short_detail == b.short_detail && a.display_clock == b.display_clock &&
         a.period == b.period && a.team_abbr == b.team_abbr && a.opp_abbr == b.opp_abbr && a.team_id == b.team_id &&
         a.opp_id == b.opp_id && a.team_score == b.team_score && a.opp_score == b.opp_score &&
         a.team_record == b.team_record && a.opp_record == b.opp_record && a.team_color == b.team_color &&
         a.opp_color == b.opp_color && a.team_logo == b.team_logo && a.opp_logo == b.opp_logo &&
         a.team_winner == b.team_winner && a.possession == b.possession && a.team_timeouts == b.team_timeouts &&
         a.opp_timeouts == b.opp_timeouts && a.last_play == b.last_play && a.down_distance == b.down_distance &&
         a.short_down_distance == b.short_down_distance && a.is_red_zone == b.is_red_zone && a.odds == b.odds &&
         a.over_under == b.over_under && a.tv == b.tv && a.venue == b.venue && a.game_name == b.game_name;
}

// ESPN's single-game document is the game's entry from the day's scoreboard on
// its own (checked against 48 live, upcoming and final games on 2026-10-13).
// So every game in every scoreboard fixture, cut out on its own, must read the
// same through parse_event as through parse_scoreboard, from both sides.
static void test_event_matches_scoreboard() {
  const char *files[] = {"fixtures/scoreboard_ncaa_live.json",          "fixtures/scoreboard_nfl.json",
                         "fixtures/scoreboard_ncaa_conf_titles.json",   "fixtures/scoreboard_ncaa_cfp_quarterfinals.json",
                         "fixtures/scoreboard_ncaa_cfp_final.json",     "fixtures/scoreboard_nfl_wild_card.json",
                         "fixtures/scoreboard_nfl_super_bowl.json"};
  int compared = 0;
  for (const char *file : files) {
    std::string json = slurp(file);
    JsonDocument doc;
    CHECK(!deserializeJson(doc, json, DeserializationOption::NestingLimit(40)));
    for (JsonObjectConst ev : doc["events"].as<JsonArrayConst>()) {
      std::string id = ev["id"] | "";
      std::string one;
      serializeJson(ev, one);
      for (JsonObjectConst c : ev["competitions"][0]["competitors"].as<JsonArrayConst>()) {
        uint32_t team = (uint32_t) atol(c["id"] | "0");
        GameSnapshot from_board, alone;
        bool ok_board = parse_scoreboard_str(json, id, team, from_board);
        bool ok_alone = parse_event_str(one, Sport::FOOTBALL, team, alone, id);
        CHECK_EQ(ok_alone, ok_board);
        if (!same_snapshot(alone, from_board)) {
          failures++;
          printf("FAIL %s: event %s team %u reads differently on its own\n", file, id.c_str(), (unsigned) team);
        }
        compared++;
      }
    }
  }
  CHECK(compared > 200);
}

static void test_scoreboard_post() {
  std::string json = slurp("fixtures/scoreboard_ncaa_live.json");
  GameSnapshot s;
  CHECK(parse_scoreboard_str(json, kPostEvent, kBallState, s));
  CHECK(s.state == GameState::POST);
  CHECK(s.completed);
  CHECK_EQ(s.team_score, 3);
  CHECK_EQ(s.opp_score, 56);
  CHECK(!s.team_winner);
  CHECK_EQ(s.team_record, std::string("0-1"));
  CHECK_EQ(s.opp_record, std::string("1-0"));
  CHECK_EQ(s.short_detail, std::string("Final"));
  GameSnapshot w;
  CHECK(parse_scoreboard_str(json, kPostEvent, kOhioState, w));
  CHECK(w.team_winner);
}

static void test_scoreboard_pre_nfl() {
  std::string json = slurp("fixtures/scoreboard_nfl.json");
  GameSnapshot s;
  CHECK(parse_scoreboard_str(json, kNflEvent, kPatriots, s));
  CHECK(s.state == GameState::PRE);
  CHECK_EQ(s.team_abbr, std::string("NE"));
  CHECK_EQ(s.opp_abbr, std::string("SEA"));
  CHECK_EQ(s.odds, std::string("SEA -3.5"));
  CHECK_EQ(s.over_under, std::string("44.5"));
  CHECK_EQ(s.tv, std::string("NBC"));
  CHECK_EQ(s.venue, std::string("Lumen Field"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-09-10T00:20Z"));
  CHECK_EQ(s.team_logo, std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nfl/500-dark/scoreboard/ne.png&w=64&h=64"));
  // The logo cache keys on the URL: the one built before the scoreboard
  // arrives must be the one the scoreboard gives, or it downloads twice.
  CHECK_EQ(team_logo_url(League::NFL, s.team_id, "NE"), s.team_logo);
  CHECK_EQ(team_logo_url(League::NFL, s.opp_id, s.opp_abbr.c_str()), s.opp_logo);
  CHECK_EQ(s.possession, 0);
}

static GameSnapshot live(int us, int them, GameState st = GameState::IN) {
  GameSnapshot s;
  s.valid = true;
  s.state = st;
  s.completed = st == GameState::POST;
  s.event_id = "1";
  s.team_abbr = "DAL";
  s.opp_abbr = "PHI";
  s.team_score = us;
  s.opp_score = them;
  s.team_color = "002a5c";
  s.opp_color = "004c54";
  return s;
}

// Live games' best-game pick and the upset alert (best_game.h).
static LiveGame lg(League l, int away, int home, int period, int clock, uint8_t away_rank = 99,
                   uint8_t home_rank = 99, const char *id = "1") {
  LiveGame g;
  g.league = (uint8_t) l;
  g.event_id = id;
  g.away_score = (int16_t) away;
  g.home_score = (int16_t) home;
  g.period = (uint8_t) period;
  g.clock_s = clock;
  g.away_rank = away_rank;
  g.home_rank = home_rank;
  return g;
}

// A Live games scan's read order and its early show (live_scan.h): the nine
// league scan that kept the board empty for 9 to 12 s.
static void test_live_scan() {
  const std::vector<League> nine = {League::NFL, League::NCAA, League::MLB, League::NBA, League::WNBA,
                                    League::MCBB, League::NHL,  League::MLS, League::EPL};
  // Nothing known yet (first scan since boot): the owner's own order.
  CHECK(scan_order(nine, 0) == nine);
  // The NBA and the NHL had games on at the last scan: they are read first,
  // in the owner's order, then the rest in theirs.
  LiveList last;
  last.push_back(lg(League::NHL, 1, 0, 2, 600, 99, 99, "h1"));
  last.push_back(lg(League::NBA, 50, 48, 2, 300, 99, 99, "b1"));
  last.push_back(lg(League::NBA, 20, 30, 1, 100, 99, 99, "b2"));
  LeagueMask mask = scan_live_leagues(last);
  CHECK(mask == (league_bit(League::NBA) | league_bit(League::NHL)));
  const std::vector<League> want = {League::NBA, League::NHL, League::NFL, League::NCAA, League::MLB,
                                    League::WNBA, League::MCBB, League::MLS, League::EPL};
  CHECK(scan_order(nine, mask) == want);
  // A league chip with two leagues, the second one live: it goes first.
  CHECK(scan_order({League::NFL, League::NBA}, mask) == (std::vector<League>{League::NBA, League::NFL}));
  // A league the owner no longer follows is never added back.
  CHECK(scan_order({League::NFL, League::MLB}, mask) == (std::vector<League>{League::NFL, League::MLB}));
  CHECK(scan_order({}, mask).empty());
  CHECK(league_bit(63) == 0x8000000000000000u && league_bit(64) == 0 && league_bit(200) == 0);

  // What the next scan goes by: a whole scan replaces it, a part of one
  // (an early show, or a league that failed) only adds.
  const LeagueMask nfl = league_bit(League::NFL);
  CHECK(scan_live_after(mask, nfl, true) == nfl);
  CHECK(scan_live_after(mask, nfl, false) == (mask | nfl));
  CHECK(scan_live_after(mask, 0, true) == 0);  // everything ended

  // The early show: only for a board with no game in progress on it.
  CHECK(scan_may_show_early(false, false));  // nothing picked yet (a settings change, startup)
  CHECK(scan_may_show_early(true, true));    // the owner's team filling in, nothing live
  CHECK(scan_may_show_early(false, true));   // the finals
  CHECK(!scan_may_show_early(true, false));  // a game is up: Switch every reads the whole scan
  // Worker, after each league: stop at the first one with a game on.
  CHECK(!scan_show_now(true, 0, 8));   // nothing on in this league: keep reading
  CHECK(scan_show_now(true, 2, 7));    // a game: show it, 7 leagues to go
  CHECK(!scan_show_now(true, 2, 0));   // the last league: that is the whole scan
  CHECK(!scan_show_now(false, 2, 7));  // a game is already up
  // Worker, after each league: a read with no answer ends the scan; one
  // that answered, even with an error, lets the rest be read.
  CHECK(scan_stops(false, 0));    // no connection, or none within the timeout
  CHECK(scan_stops(false, -1));   // the connection failed
  CHECK(!scan_stops(false, 404));
  CHECK(!scan_stops(false, 500));
  CHECK(!scan_stops(false, 429)); // a refusal backs off through the job, as before
  CHECK(!scan_stops(false, 200)); // answered but didn't parse
  CHECK(!scan_stops(true, 200));
  CHECK(!scan_stops(true, 0));    // read fine (a status left by another task)

  // The rest of the scan, Pick the best game off: the game shown stays,
  // whatever else turned up, so there is no switch on screen.
  LiveList all = last;
  all.push_back(lg(League::NFL, 21, 21, 4, 60, 99, 99, "f1"));  // tied late: the best game by far
  CHECK_EQ(live_index(all, "b1"), 1);
  CHECK_EQ(live_index(all, "nope"), -1);
  CHECK_EQ(live_index(all, ""), -1);
  CHECK_EQ(scan_keep_shown(all, "b1", true, false), 1);

  // Favorite #1's card while a new Live games scan runs: a game to come, read
  // in the last six hours. Kickoff 7:15 PM, now 10:16 AM on 2026-12-07 (the
  // bench run that measured 3.6 s without it).
  {
    const uint32_t six_h = 6u * 3600u * 1000u;
    const int64_t kick = 1796692500, now = 1796660160;
    CHECK(kept_card_now(true, true, false, kick, now, 20000, six_h));
    CHECK(!kept_card_now(false, true, false, kick, now, 20000, six_h));  // never read
    CHECK(!kept_card_now(true, false, false, kick, now, 20000, six_h));  // live or final: a score to read
    CHECK(!kept_card_now(true, true, false, kick, now, six_h, six_h));   // six hours old
    CHECK(kept_card_now(true, true, false, kick, now, six_h - 1, six_h));
    CHECK(!kept_card_now(true, true, false, kick, kick, 20000, six_h));      // kickoff now: may be on
    CHECK(!kept_card_now(true, true, false, kick, kick + 60, 20000, six_h));  // ESPN still says pre
    CHECK(kept_card_now(true, true, true, now - 3600, now, 20000, six_h));    // TBD: midnight placeholder
    CHECK(!kept_card_now(true, true, false, kick, now, 0, 0));                // no age allowed: never
    // millis() wrapped since the read (read at 4294967000, now 100): the
    // unsigned difference is still the 396 ms that passed.
    const uint32_t wrapped = 100u - 4294967000u;
    CHECK_EQ((int) wrapped, 396);
    CHECK(kept_card_now(true, true, false, kick, now, wrapped, six_h));
  }
  // A rescan (Switch every) is not the rest of a scan: it moves on as before.
  CHECK_EQ(scan_keep_shown(all, "b1", false, false), -1);
  // The shown game ended meanwhile and left the list: pick again.
  CHECK_EQ(scan_keep_shown(all, "gone", true, false), -1);
  // Pick the best game on: best_live_game decides. It stays for a near-tie
  // and moves once for a clearly better game.
  CHECK_EQ(scan_keep_shown(all, "b1", true, true), -1);
  CHECK_EQ((int) best_live_game(all, "b1"), 3);
  LiveList close = last;
  close.push_back(lg(League::NFL, 50, 47, 2, 300, 99, 99, "f2"));
  CHECK_EQ((int) best_live_game(close, "b1"), 1);
}

static void test_best_game() {
  // The scan reads where each game stands.
  std::string json = slurp("fixtures/scoreboard_ncaa_live.json");
  LiveList games;
  CHECK(parse_live_games(json, games));
  const LiveGame *ore = nullptr;
  for (auto &g : games) {
    g.league = (uint8_t) League::NCAA;
    if (g.event_id == kLiveEvent)
      ore = &g;
  }
  CHECK(ore != nullptr);
  if (ore != nullptr) {
    CHECK_EQ((int) ore->away_score, 24);
    CHECK_EQ((int) ore->home_score, 24);
    CHECK_EQ((int) ore->period, 4);
    CHECK_EQ((int) ore->clock_s, 900);
    CHECK_EQ((int) ore->away_rank, 99);
    CHECK_EQ((int) ore->home_rank, 2);
  }
  // #2 Oregon tied with Boise State in the 4th beats the blowouts and the
  // closer games still in the 3rd.
  CHECK_EQ(games[best_live_game(games, "")].event_id, std::string(kLiveEvent));
  // The same holds with finals and pending asked for (the no-team scan).
  LiveList again;
  FinalList finals;
  PendingList pending;
  int64_t next = 0;
  CHECK(parse_live_games(json, again, &next, &finals, &pending));
  CHECK_EQ(again.size(), games.size());
  for (size_t i = 0; i < again.size() && i < games.size(); i++)
    CHECK_EQ((int) again[i].home_score, (int) games[i].home_score);

  CHECK_EQ(clock_seconds("8:27"), 507);
  CHECK_EQ(clock_seconds("12.3"), 12);
  CHECK_EQ(clock_seconds("65'"), 3900);
  CHECK_EQ(clock_seconds("90'+3'"), 5400);
  CHECK_EQ(clock_seconds(""), -1);
  CHECK_EQ(clock_seconds("99999999999:00"), -1);
  CHECK_EQ(clock_seconds("1:99999999999"), -1);
  CHECK_EQ(clock_seconds("9:05"), 545);
  CHECK_EQ(clock_seconds("END"), -1);
  CHECK_EQ(clock_seconds(":30"), -1);
  // An over/under far past int's range prints as a decimal (the fuzzer's find).
  JsonDocument ou;
  deserializeJson(ou, "[44, 47.5, 2.14748e10]");
  CHECK_EQ(espn::detail::format_over_under(ou[0]), std::string("44"));
  CHECK_EQ(espn::detail::format_over_under(ou[1]), std::string("47.5"));
  CHECK(espn::detail::format_over_under(ou[2]).find('.') != std::string::npos);

  CHECK_EQ(game_progress(League::NCAA, 4, 900), 750);
  CHECK_EQ(game_progress(League::NFL, 1, 900), 0);
  CHECK_EQ(game_progress(League::NFL, 4, 0), 1000);
  CHECK_EQ(game_progress(League::NBA, 3, 507), 573);
  CHECK_EQ(game_progress(League::MCBB, 2, 600), 750);
  CHECK_EQ(game_progress(League::MLB, 7, 0), 777);
  CHECK_EQ(game_progress(League::EPL, 1, 1500), 277);
  CHECK_EQ(game_progress(League::NHL, 4, 300), 1000);
  CHECK_EQ(game_progress(League::NFL, 0, 0), 0);
  CHECK(in_overtime(League::NFL, 5));
  CHECK(!in_overtime(League::MCBB, 2));
  CHECK(in_overtime(League::MLB, 10));

  // Volleyball: two sets for either side is late, whichever set it is.
  CHECK(late_in_game(lg(League::WCVB, 2, 0, 3, -1)));
  CHECK(late_in_game(lg(League::WCVB, 0, 2, 3, -1)));
  CHECK(!late_in_game(lg(League::WCVB, 1, 1, 3, -1)));

  // Upset alert: the better-ranked side trails late.
  CHECK(upset_alert(lg(League::NCAA, 24, 21, 4, 600, 99, 2)));
  CHECK(!upset_alert(lg(League::NCAA, 21, 24, 4, 600, 99, 2)));  // the ranked side leads
  CHECK(!upset_alert(lg(League::NCAA, 24, 24, 4, 600, 99, 2)));  // tied
  CHECK(!upset_alert(lg(League::NCAA, 24, 21, 3, 600, 99, 2)));  // not late yet
  CHECK(upset_alert(lg(League::NCAA, 27, 24, 5, -1, 99, 2)));    // overtime
  CHECK(upset_alert(lg(League::NCAA, 17, 20, 4, 300, 3, 18)));   // #3 trails #18
  CHECK(!upset_alert(lg(League::NCAA, 20, 17, 4, 300, 3, 18)));
  CHECK(!upset_alert(lg(League::MCBB, 70, 60, 2, 660, 99, 5)));  // 11 minutes left
  CHECK(upset_alert(lg(League::MCBB, 70, 60, 2, 540, 99, 5)));   // 9 minutes left
  CHECK(!upset_alert(lg(League::NBA, 100, 90, 4, 60)));          // no ranks in the pros

  // Close beats lopsided, late beats early, overtime beats regulation.
  int tie_late = live_interest(lg(League::NFL, 21, 21, 4, 120));
  int tie_early = live_interest(lg(League::NFL, 7, 7, 1, 600));
  int blowout = live_interest(lg(League::NFL, 35, 3, 4, 120));
  int one_score = live_interest(lg(League::NFL, 17, 21, 4, 120));
  int ot = live_interest(lg(League::NFL, 24, 24, 5, 400));
  CHECK(tie_late > tie_early);
  CHECK(tie_late > one_score);
  CHECK(one_score > blowout);
  CHECK(ot > tie_late);
  CHECK_EQ(blowout, 0);
  // An AP rank and an upset add on.
  CHECK(live_interest(lg(League::NCAA, 14, 14, 2, 300, 99, 4)) > live_interest(lg(League::NCAA, 14, 14, 2, 300)));
  CHECK(live_interest(lg(League::NCAA, 28, 10, 4, 300, 99, 4)) > tie_late);  // #4 down 18 late
  CHECK(live_interest(lg(League::NHL, 2, 2, 3, 300)) > live_interest(lg(League::NHL, 4, 1, 3, 300)));
  CHECK(live_interest(lg(League::MLB, 3, 3, 9, 0)) > live_interest(lg(League::MLB, 3, 3, 3, 0)));

  // The game on the board keeps it against a near tie, not a clearly better one.
  LiveList two = {lg(League::NFL, 17, 21, 4, 120, 99, 99, "a"), lg(League::NFL, 21, 21, 4, 120, 99, 99, "b")};
  CHECK_EQ(two[best_live_game(two, "")].event_id, std::string("b"));
  CHECK_EQ(two[best_live_game(two, "a")].event_id, std::string("b"));  // 75 x 3 is well short of a tie's 300
  two[0] = lg(League::NFL, 21, 21, 4, 150, 99, 99, "a");
  CHECK_EQ(two[best_live_game(two, "a")].event_id, std::string("a"));
  // A game the board saw end goes last, even when the scan still lists it.
  two[0] = lg(League::NFL, 21, 21, 4, 0, 99, 99, "a");
  CHECK_EQ(two[best_live_game(two, "a", true)].event_id, std::string("b"));
  LiveList one = {two[0]};
  CHECK_EQ(best_live_game(one, "a", true), (size_t) 0);
  LiveList empty;
  CHECK_EQ(best_live_game(empty, ""), (size_t) 0);

  // Breaks in play: the only time the pick moves off the game on the board.
  GameSnapshot s = live(14, 10);
  for (const char *d : {"End of 3rd", "End 5th", "Mid 7th", "Halftime", "HT", "End of 1st Quarter"}) {
    s.short_detail = d;
    CHECK(at_break(s));
  }
  for (const char *d : {"8:27 - 3rd", "Top 7th", "Bot 3rd", "25'", "0:00 - 2nd", ""}) {
    s.short_detail = d;
    CHECK(!at_break(s));
  }
  CHECK(at_break(live(14, 10, GameState::POST)));
  CHECK(at_break(GameSnapshot{}));
  // Pick the best game's breaks: every break, and in soccer from 45' to the
  // half and from 90' on; the rest is play.
  GameSnapshot fut = live(1, 0);
  fut.sport = Sport::SOCCER;
  for (const char *d : {"45'", "45'+2'", "HT", "90'", "90'+4'", "105'", "120'+1'"}) {
    fut.short_detail = d;
    CHECK(pick_break(fut));
  }
  for (const char *d : {"1'", "25'", "44'", "46'", "89'", ""}) {
    fut.short_detail = d;
    CHECK(!pick_break(fut));
  }
  // Play is still on at 90', so Jump to the action's at_break says no.
  fut.short_detail = "90'+2'";
  CHECK(!at_break(fut));
  // The same minute in another sport is not a soccer clock.
  s.short_detail = "45'";
  CHECK(!pick_break(s));
  s.short_detail = "End of 3rd";
  CHECK(pick_break(s));

  // When Live games looks for another game. Switch every 1 minute.
  const uint32_t sw = 60 * 1000, m5 = 5 * 60 * 1000;
  CHECK(!rotate_due(30 * 1000, sw, false, false, false, false, false));  // random: the timer
  CHECK(rotate_due(sw, sw, false, false, false, false, false));
  CHECK(!rotate_due(sw, sw, false, false, true, false, false));  // best: mid-play, no
  CHECK(rotate_due(sw, sw, false, false, true, true, false));    // at a break
  // A look at this break kept the game: no second scan until play resumes,
  // however long the intermission.
  CHECK(!rotate_due(18 * sw, sw, false, false, true, true, true));
  CHECK(rotate_due(sw, sw, false, true, true, false, true));  // Alternate: the plain timer
  // Stick with a favorite up: a slow look, at least every 5 minutes.
  CHECK(!rotate_due(4 * sw, sw, true, true, true, true, false));
  CHECK(rotate_due(m5, sw, true, true, true, false, false));
  CHECK(!rotate_due(m5, 10 * sw, true, true, false, false, false));  // or Switch every when longer
  CHECK(rotate_due(10 * sw, 10 * sw, true, true, false, false, false));
  // Switch every 5 s: the plain timer at 5 s; a favorite held still waits 5 minutes.
  CHECK(!rotate_due(4999, 5000, false, false, false, false, false));
  CHECK(rotate_due(5000, 5000, false, false, false, false, false));
  CHECK(!rotate_due(5000, 5000, true, true, false, false, false));
  CHECK(rotate_due(m5, 5000, true, true, false, false, false));

  // Under a minute, a switch picks from the last scan's games while that
  // scan is under a minute old: the leagues are read once a minute at most.
  const uint32_t t0 = 100000;
  CHECK(rotate_list_fresh(t0 + 5000, t0, 5, true));
  CHECK(rotate_list_fresh(t0 + 59999, t0, 45, true));
  CHECK(!rotate_list_fresh(t0 + 60000, t0, 5, true));  // a minute old: read the leagues again
  CHECK(!rotate_list_fresh(t0 + 5000, t0, 60, true));   // a minute or more: a scan, as before
  CHECK(!rotate_list_fresh(t0 + 5000, 0, 5, true));     // no scan kept yet
  CHECK(!rotate_list_fresh(t0 + 5000, t0, 5, false));   // the owner changed the leagues or the mode
  CHECK(rotate_list_fresh(5000, 0xFFFFFFFFu - 1000, 5, true));  // millis() wrapped: still 6 s old
  // Which switches come on the plain timer: a random pick, and Alternate with
  // a favorite up, Pick the best game on or off.
  CHECK(rotate_on_timer(false, false, false));
  CHECK(rotate_on_timer(false, true, false));
  CHECK(rotate_on_timer(false, true, true));
  CHECK(!rotate_on_timer(false, false, true));
  CHECK(!rotate_on_timer(true, true, false));
  // The next read waits no longer than what's left of Switch every; a game's
  // read is every 10 s (IN_INTERVAL in gameday.cpp).
  CHECK_EQ(rotate_wait_ms(10000, 0, 5000, false, false, false), 5000u);
  CHECK_EQ(rotate_wait_ms(10000, 3000, 5000, false, false, false), 2000u);
  CHECK_EQ(rotate_wait_ms(10000, 7000, 5000, false, false, false), 0u);      // overdue: read now
  CHECK_EQ(rotate_wait_ms(10000, 10000, 15000, false, false, false), 5000u);  // 15 s: at 15, not at 20
  CHECK_EQ(rotate_wait_ms(10000, 0, 60000, false, false, false), 10000u);     // the game's own read comes first
  CHECK_EQ(rotate_wait_ms(10000, 0, 5000, false, true, true), 5000u);         // Alternate over Pick the best game
  CHECK_EQ(rotate_wait_ms(10000, 0, 5000, true, true, false), 10000u);        // Stick: at least 5 minutes anyway
  CHECK_EQ(rotate_wait_ms(10000, 0, 5000, false, false, true), 10000u);       // Pick the best game: at a break
  // A switch that will read every league starts early by the last such
  // read's time, at most half the switch; one from a fresh list is on time.
  CHECK_EQ(rotate_lead_ms(t0 + 30000, t0, 30, true, 4000), 0u);       // list 30 s old then: from the list
  CHECK_EQ(rotate_lead_ms(t0 + 60000, t0, 30, true, 4000), 4000u);    // a minute old then: read them, 4 s early
  CHECK_EQ(rotate_lead_ms(t0 + 90000, t0, 45, true, 4300), 4300u);
  CHECK_EQ(rotate_lead_ms(t0 + 60000, t0, 5, true, 4000), 2500u);     // at most half of 5 s
  CHECK_EQ(rotate_lead_ms(t0 + 5000, 0, 15, true, 3000), 3000u);      // no list kept: reads them
  CHECK_EQ(rotate_lead_ms(t0 + 5000, t0, 15, false, 3000), 3000u);    // the owner changed what it follows
  CHECK_EQ(rotate_lead_ms(t0 + 60000, t0, 60, true, 4000), 0u);       // a minute or more: as before
  CHECK_EQ(rotate_lead_ms(t0 + 60000, t0, 30, true, 0), 0u);          // no read timed yet

  // From a switch until the new game's first read lands, Live games still
  // follows a live game (updates.md: no update or "Update ready" during one).
  // At 5 s that gap opens every 5 s; a read that never lands lets go at 30 s.
  CHECK(pick_awaits_read(true, false, t0, t0));               // the switch's own moment
  CHECK(pick_awaits_read(true, false, t0, t0 + 1200));        // the first read still in flight
  CHECK(pick_awaits_read(true, false, t0, t0 + 29999));
  CHECK(!pick_awaits_read(true, false, t0, t0 + 30000));      // no read in 30 s: not known to be on
  CHECK(!pick_awaits_read(true, true, t0, t0 + 1200));        // read in: the game's own state says
  CHECK(!pick_awaits_read(false, false, t0, t0 + 1200));      // nothing live, or the owner's team
  CHECK(!pick_awaits_read(true, false, 0, t0));               // no pick made
  CHECK(pick_awaits_read(true, false, 0xFFFFFFFFu - 500, 1000));  // millis() wrapped: 1.5 s after

  // Game leaders at halftime: the read and the card's 10 s turn must fit
  // before a switch on the plain timer, or the read waits for a longer visit.
  CHECK(!leaders_fit(0, 5000));          // 5 s: never
  CHECK(!leaders_fit(4000, 5000));       // the read used to start at the switch, holding it up
  CHECK(!leaders_fit(0, 10000));         // 10 s: never
  CHECK(!leaders_fit(10000, 15000));     // 15 s: the next read after the switch's is at 10 s
  CHECK(leaders_fit(10000, 30000));      // 30 s: 20 s left at that read
  CHECK(leaders_fit(1000, 60000));       // 1 minute just after a switch
  CHECK(!leaders_fit(50000, 60000));     // 10 s before it: on the next visit
  CHECK(!leaders_fit(70000, 60000));     // overdue
  // held, on_fav, Pick the best game, a scan under a minute old, its games
  CHECK(live_turn(false, false, false, true, 3) == LiveTurn::ENDS);   // somebody else's game, on the timer
  CHECK(live_turn(false, true, true, true, 2) == LiveTurn::ENDS);     // two favorites on Alternate
  CHECK(live_turn(false, false, true, true, 3) == LiveTurn::STAYS);   // Pick the best game: at a break
  CHECK(live_turn(true, true, false, true, 2) == LiveTurn::STAYS);    // a favorite held by Stick
  CHECK(live_turn(false, true, false, true, 1) == LiveTurn::STAYS);   // the only favorite on: the switch keeps it
  CHECK(live_turn(false, false, false, true, 1) == LiveTurn::STAYS);  // the only game on
  // Back from minutes away the list is too old to say, whatever it had
  CHECK(live_turn(false, true, false, false, 1) == LiveTurn::UNKNOWN);
  CHECK(live_turn(false, false, false, false, 0) == LiveTurn::UNKNOWN);
  CHECK(live_turn(false, true, false, false, 2) == LiveTurn::UNKNOWN);
  CHECK(live_turn(true, true, false, false, 0) == LiveTurn::STAYS);   // held: no scan needed
  CHECK(live_turn(false, false, true, false, 0) == LiveTurn::STAYS);

  // A scan that picks the game already on the board keeps it, last read and
  // all, Pick the best game on or off. Seen from the away side (id 7).
  {
    GameSnapshot read1 = live(0, 0);
    read1.sport = Sport::SOCCER;
    read1.short_detail = "60'";
    CHECK(keep_on_rescan(read1, "1", 7, true, "1", 7));
    CHECK(!keep_on_rescan(read1, "1", 7, true, "2", 7));    // another game: fresh
    CHECK(!keep_on_rescan(read1, "1", 7, true, "1", 9));    // the other side: fresh
    CHECK(!keep_on_rescan(read1, "1", 7, false, "1", 7));   // nothing live, or the owner's team
    CHECK(!keep_on_rescan(GameSnapshot{}, "1", 7, true, "1", 7));  // not read yet
    CHECK(!keep_on_rescan(read1, "", 7, true, "", 7));
    GameSnapshot ended = read1;
    ended.state = GameState::POST;
    CHECK(!keep_on_rescan(ended, "1", 7, true, "1", 7));  // the board saw it end
    // The goal lands on the read right after the scan. Kept, the read before
    // it is still there to compare against, and the goal splashes; started
    // fresh (what a scan with Best game off used to do), it went unseen.
    GameSnapshot read2 = read1;
    read2.opp_score = 1;
    read2.short_detail = "61'";
    GameSnapshot kept = keep_on_rescan(read1, "1", 7, true, "1", 7) ? read1 : GameSnapshot{};
    CHECK_EQ(decide_splash(kept, read2, true, true).text, std::string("PHI GOAL"));
    CHECK_EQ(decide_splash(GameSnapshot{}, read2, true, true).text, std::string(""));
  }

  // A poll of the followed game, the away side as team, checked for an upset.
  GameSnapshot p = live(24, 21);
  p.period = 4;
  p.display_clock = "4:12";
  LiveGame v = live_view(p, (uint8_t) League::NCAA, 99, 2);
  CHECK_EQ((int) v.clock_s, 252);
  CHECK_EQ((int) v.away_score, 24);
  CHECK(upset_alert(v));
  CHECK(!upset_alert(live_view(p, (uint8_t) League::NCAA, 2, 99)));
}

// Pick the best game's saved bits (best_game.h): off on a new panel and,
// once, on every panel updated from firmware that had it on; the owner's
// choice after that sticks. saved is the byte in flash, read again at each
// start.
static void test_best_game_switch() {
  // A new panel, or one after a factory reset: the blob loads as zeros.
  CHECK(!best_game_on(0));
  // Saved by firmware from before: 0 was on, kLiveRandom off. Both start off.
  uint8_t saved = 0;
  CHECK(!best_game_on(saved));
  CHECK(!best_game_on(kLiveRandom));
  // The owner turns it back on. Nothing at start changes the saved byte, so
  // it reads on after every restart and later update.
  saved = best_game_set(saved, true);
  CHECK(best_game_on(saved));
  CHECK_EQ((int) saved, (int) kLiveBest);
  // Firmware from before reads on too after a rollback (kLiveRandom clear).
  CHECK((saved & kLiveRandom) == 0);
  // Off again: off here and in firmware from before.
  saved = best_game_set(saved, false);
  CHECK(!best_game_on(saved));
  CHECK((saved & kLiveRandom) != 0);
  // Back on from off, then off from a rollback's firmware (it sets only
  // kLiveRandom): off here as well.
  saved = best_game_set(saved, true);
  CHECK(best_game_on(saved));
  CHECK(!best_game_on((uint8_t) (saved | kLiveRandom)));
  // Setting the same value again changes nothing (no flash write).
  CHECK_EQ((int) best_game_set(saved, true), (int) saved);
  CHECK_EQ((int) best_game_set(0, false), (int) kLiveRandom);
  // The byte's other bits are left alone.
  CHECK_EQ((int) (best_game_set(0xF0, true) & 0xF0), 0xF0);
  CHECK_EQ((int) (best_game_set(0xF0, false) & 0xF0), 0xF0);
}

// Home Assistant's score and final events (ha_events.h). The scores and finals of a tracker's events, for the tests that predate
// the other kinds.
static std::vector<HaEvent> sf(std::vector<HaEvent> v) {
  std::vector<HaEvent> out;
  for (auto &e : v)
    if (e.kind == HaKind::SCORE || e.kind == HaKind::FINAL)
      out.push_back(e);
  return out;
}

// Back on the Scoreboard after a page with no game on it (showing.h): the
// scores from while it was away never fire, the next ones do.
static void test_ha_events_after_away() {
  HaTracker t;
  sf(t.update(live(7, 0), false));
  t.clear();  // the panel left the Scoreboard
  CHECK(sf(t.update(live(21, 3), false)).empty());  // two touchdowns and a field goal while away
  auto e = sf(t.update(live(28, 3), false));
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].play, std::string("touchdown"));
  CHECK_EQ(e[0].team_score, 28);
}

static void test_ha_events() {
  HaTracker t;
  // The first read of a game fires nothing, a repeat of it nothing either.
  CHECK(sf(t.update(live(7, 0), false)).empty());
  CHECK(sf(t.update(live(7, 0), false)).empty());
  // A field goal for us, then a touchdown for them.
  auto e = sf(t.update(live(10, 0), false));
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].team, std::string("DAL"));
  CHECK_EQ(e[0].opponent, std::string("PHI"));
  CHECK_EQ(e[0].play, std::string("field_goal"));
  CHECK_EQ(e[0].points, 3);
  CHECK_EQ(e[0].team_score, 10);
  CHECK_EQ(e[0].opponent_score, 0);
  CHECK_EQ(e[0].sport, std::string("football"));
  CHECK(e[0].my_team);
  e = sf(t.update(live(10, 7), false));
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].team, std::string("PHI"));
  CHECK_EQ(e[0].play, std::string("touchdown"));
  CHECK_EQ(e[0].team_score, 7);
  CHECK_EQ(e[0].opponent_score, 10);
  CHECK(!e[0].my_team);
  // Both sides between two reads, ours first; a score taken back fires nothing.
  e = sf(t.update(live(12, 8), false));
  CHECK_EQ(e.size(), (size_t) 2);
  CHECK_EQ(e[0].play, std::string("two_point"));
  CHECK_EQ(e[1].play, std::string("extra_point"));
  // (It holds kHaStepBackHoldS before it counts: an old copy of the
  // document would go back the same way, ha_events_stale below.)
  HaContext later;
  CHECK(t.update(live(10, 8), later).empty());
  later.mono_ms = kHaStepBackHoldS * 1000;
  CHECK(t.update(live(10, 8), later).empty());
  // A score on the last play comes with the final.
  e = sf(t.update(live(13, 8, GameState::POST), false));
  CHECK_EQ(e.size(), (size_t) 2);
  CHECK_EQ(e[0].play, std::string("field_goal"));
  CHECK_EQ(e[1].play, std::string("final"));
  CHECK_EQ(e[1].team, std::string("DAL"));
  CHECK_EQ(e[1].result, std::string("win"));
  CHECK_EQ(e[1].winner, std::string("DAL"));
  CHECK(e[1].my_team);
  CHECK(sf(t.update(live(13, 8, GameState::POST), false)).empty());  // once

  // A suspended game goes to post without completed: no final.
  HaTracker s;
  sf(s.update(live(3, 0), false));
  GameSnapshot sus = live(3, 0, GameState::POST);
  sus.completed = false;
  CHECK(sf(s.update(sus, false)).empty());
  // A game first seen as a final, or before kickoff, fires nothing.
  HaTracker f;
  CHECK(sf(f.update(live(20, 3, GameState::POST), false)).empty());
  HaTracker pre;
  CHECK(sf(pre.update(live(0, 0, GameState::PRE), false)).empty());
  CHECK(sf(pre.update(live(0, 0), false)).empty());

  // The Live modes: nobody's team. The final names the left side.
  HaTracker n;
  sf(n.update(live(0, 0), true));
  e = sf(n.update(live(6, 0), true));
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK(!e[0].my_team);
  e = sf(n.update(live(6, 9, GameState::POST), true));
  CHECK_EQ(e.size(), (size_t) 2);
  CHECK_EQ(e[1].result, std::string("loss"));
  CHECK_EQ(e[1].winner, std::string("PHI"));
  CHECK(!e[1].my_team);

  // Two games alternating on the board each keep their own last read.
  HaTracker a;
  GameSnapshot g2 = live(0, 0);
  g2.event_id = "2";
  g2.team_abbr = "KC";
  g2.opp_abbr = "BUF";
  sf(a.update(live(0, 0), false));
  sf(a.update(g2, false));
  CHECK_EQ(sf(a.update(live(7, 0), false)).size(), (size_t) 1);
  g2.opp_score = 3;
  e = sf(a.update(g2, false));
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].team, std::string("BUF"));
  // The same game read from the other side doesn't fire.
  GameSnapshot flip = live(0, 7);
  flip.team_abbr = "PHI";
  flip.opp_abbr = "DAL";
  CHECK(sf(a.update(flip, false)).empty());

  // The game followed least recently is the one forgotten: game 2, read
  // again in the middle of twelve other games, is still known; game 1 isn't.
  for (int i = 3; i <= 8; i++) {
    GameSnapshot o = live(0, 0);
    o.event_id = std::to_string(i);
    sf(a.update(o, false));
  }
  sf(a.update(g2, false));
  for (int i = 9; i <= 14; i++) {
    GameSnapshot o = live(0, 0);
    o.event_id = std::to_string(i);
    sf(a.update(o, false));
  }
  g2.opp_score = 6;
  CHECK_EQ(sf(a.update(g2, false)).size(), (size_t) 1);
  CHECK(sf(a.update(live(14, 0), false)).empty());  // a first read again

  // Other sports' plays.
  HaTracker b;
  GameSnapshot mlb = live(1, 0);
  mlb.sport = Sport::BASEBALL;
  sf(b.update(mlb, false));
  mlb.team_score = 3;
  mlb.mlb.play_type = "Home Run";
  e = sf(b.update(mlb, false));
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].play, std::string("home_run"));
  CHECK_EQ(e[0].points, 2);
  CHECK_EQ(e[0].sport, std::string("baseball"));
  mlb.mlb.play_type = "Single";
  mlb.last_play = "Smith singled to left, Jones scored.";
  mlb.opp_score = 1;
  CHECK_EQ(sf(b.update(mlb, false))[0].play, std::string("run"));
  HaTracker nhl;
  GameSnapshot h = live(0, 0);
  h.sport = Sport::HOCKEY;
  sf(nhl.update(h, false));
  h.opp_score = 1;
  CHECK_EQ(sf(nhl.update(h, false))[0].play, std::string("goal"));
  HaTracker nba;
  GameSnapshot bb = live(50, 48);
  bb.sport = Sport::BASKETBALL;
  sf(nba.update(bb, false));
  bb.team_score = 53;
  CHECK_EQ(sf(nba.update(bb, false))[0].play, std::string("score"));
  // A level soccer game decided on penalties.
  HaTracker soc;
  GameSnapshot fc = live(1, 1);
  fc.sport = Sport::SOCCER;
  sf(soc.update(fc, false));
  fc.state = GameState::POST;
  fc.completed = true;
  fc.soc.team_shootout = 3;
  fc.soc.opp_shootout = 4;
  e = sf(soc.update(fc, false));
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].result, std::string("loss"));
  CHECK_EQ(e[0].winner, std::string("PHI"));
  // A second leg won on penalties after losing the leg itself 1-2.
  HaTracker leg;
  GameSnapshot lg = live(1, 2);
  lg.sport = Sport::SOCCER;
  sf(leg.update(lg, false));
  lg.state = GameState::POST;
  lg.completed = true;
  lg.soc.team_shootout = 4;
  lg.soc.opp_shootout = 3;
  e = sf(leg.update(lg, false));
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].result, std::string("win"));
  fc.soc.team_shootout = fc.soc.opp_shootout = -1;
  HaTracker draw;
  fc.state = GameState::IN;
  sf(draw.update(fc, false));
  fc.state = GameState::POST;
  e = sf(draw.update(fc, false));
  CHECK_EQ(e[0].result, std::string("draw"));
  CHECK_EQ(e[0].winner, std::string(""));
}

// The kinds of a tracker's events, in order: "start,score,lead_change".
static std::string kinds(const std::vector<HaEvent> &v) {
  std::string out;
  for (const auto &e : v)
    out += (out.empty() ? "" : ",") + std::string(ha_kind_name(e.kind));
  return out;
}

static HaContext ha_ctx(uint32_t mono_s = 0) {
  HaContext c;
  c.league = "nfl";
  c.mono_ms = mono_s * 1000;
  return c;
}

// The start, a change of lead and the end of each period (ha_events.h).
static void test_ha_game_events() {
  HaTracker t;
  HaContext c = ha_ctx();
  // Seen before the start, then under way: the start, with the colors.
  CHECK(t.update(live(0, 0, GameState::PRE), c).empty());
  CHECK(t.update(live(0, 0, GameState::PRE), c).empty());
  GameSnapshot g = live(0, 0);
  g.period = 1;
  g.short_detail = "15:00 - 1st";
  auto e = t.update(g, c);
  CHECK_EQ(kinds(e), std::string("start"));
  CHECK_EQ(e[0].team, std::string("DAL"));
  CHECK_EQ(e[0].league, std::string("nfl"));
  CHECK_EQ(e[0].team_rgb, (uint32_t) 0x002a5c);
  CHECK_EQ(e[0].opponent_rgb, (uint32_t) 0x004c54);
  CHECK(e[0].my_team);
  CHECK(t.update(g, c).empty());  // once
  // The first score takes the lead; the other side's goes ahead; a tie.
  g.team_score = 7;
  e = t.update(g, c);
  CHECK_EQ(kinds(e), std::string("score,lead_change"));
  CHECK_EQ(e[1].change, std::string("took_lead"));
  CHECK_EQ(e[1].leader, std::string("DAL"));
  CHECK_EQ(e[1].previous_leader, std::string(""));
  CHECK_EQ(e[1].team, std::string("DAL"));
  CHECK(e[1].my_team);
  g.opp_score = 10;
  e = t.update(g, c);
  CHECK_EQ(kinds(e), std::string("score,lead_change"));
  CHECK_EQ(e[1].change, std::string("lead_change"));
  CHECK_EQ(e[1].leader, std::string("PHI"));
  CHECK_EQ(e[1].previous_leader, std::string("DAL"));
  CHECK_EQ(e[1].team, std::string("PHI"));
  CHECK_EQ(e[1].team_score, 10);
  CHECK_EQ(e[1].opponent_score, 7);
  CHECK(!e[1].my_team);
  g.team_score = 10;
  e = t.update(g, c);
  CHECK_EQ(kinds(e), std::string("score,lead_change"));
  CHECK_EQ(e[1].change, std::string("tied"));
  CHECK_EQ(e[1].leader, std::string(""));
  CHECK_EQ(e[1].team, std::string("DAL"));
  // A score that keeps the lead where it was has no lead event.
  g.team_score = 17;
  CHECK_EQ(kinds(t.update(g, c)), std::string("score,lead_change"));
  g.team_score = 20;
  CHECK_EQ(kinds(t.update(g, c)), std::string("score"));

  // The break after a period, once; the next period has nothing more.
  g.short_detail = "End of 1st";
  e = t.update(g, c);
  CHECK_EQ(kinds(e), std::string("period"));
  CHECK_EQ(e[0].period, 1);
  CHECK_EQ(e[0].period_name, std::string("1st quarter"));
  CHECK(t.update(g, c).empty());
  g.period = 2;
  g.short_detail = "14:55 - 2nd";
  CHECK(t.update(g, c).empty());
  g.short_detail = "Halftime";
  e = t.update(g, c);
  CHECK_EQ(kinds(e), std::string("period"));
  CHECK_EQ(e[0].period_name, std::string("2nd quarter"));
  g.period = 3;
  g.short_detail = "15:00 - 3rd";
  CHECK(t.update(g, c).empty());
  // A break the panel missed: the next period under way ends the last one.
  g.period = 4;
  g.short_detail = "11:20 - 4th";
  e = t.update(g, c);
  CHECK_EQ(kinds(e), std::string("period"));
  CHECK_EQ(e[0].period, 3);
  g.period = 5;
  g.short_detail = "10:00 - OT";
  CHECK_EQ(t.update(g, c)[0].period_name, std::string("4th quarter"));
  // Two breaks missed in one gap: both periods, in order.
  HaTracker gap;
  GameSnapshot q1 = live(3, 0);
  q1.period = 1;
  q1.short_detail = "5:00 - 1st";
  gap.update(q1, c);
  q1.period = 3;
  q1.short_detail = "12:00 - 3rd";
  e = gap.update(q1, c);
  CHECK_EQ(kinds(e), std::string("period,period"));
  CHECK_EQ(e[0].period, 1);
  CHECK_EQ(e[1].period, 2);
  CHECK_EQ(e[1].period_name, std::string("2nd quarter"));
  CHECK(gap.update(q1, c).empty());
  // The final ends the last period itself.
  g.state = GameState::POST;
  g.completed = true;
  CHECK_EQ(kinds(t.update(g, c)), std::string("final"));

  // The words for each sport's periods.
  GameSnapshot w = live(0, 0);
  CHECK_EQ(ha_period_name(w, 5), std::string("overtime"));
  CHECK_EQ(ha_period_name(w, 6), std::string("2nd overtime"));
  w.sport = Sport::HOCKEY;
  CHECK_EQ(ha_period_name(w, 3), std::string("3rd period"));
  CHECK_EQ(ha_period_name(w, 4), std::string("overtime"));
  CHECK_EQ(ha_period_name(w, 5), std::string("shootout"));  // regular season
  w.nhl.playoffs = true;
  CHECK_EQ(ha_period_name(w, 5), std::string("2nd overtime"));
  w.sport = Sport::SOCCER;
  CHECK_EQ(ha_period_name(w, 1), std::string("1st half"));
  CHECK_EQ(ha_period_name(w, 2), std::string("2nd half"));
  CHECK_EQ(ha_period_name(w, 3), std::string("1st half of extra time"));
  CHECK_EQ(ha_period_name(w, 4), std::string("2nd half of extra time"));
  CHECK_EQ(ha_period_name(w, 5), std::string("penalties"));
  w.sport = Sport::BASKETBALL;
  w.nba.regulation = 2;
  CHECK_EQ(ha_period_name(w, 2), std::string("2nd half"));
  w.nba.regulation = 4;
  CHECK_EQ(ha_period_name(w, 2), std::string("2nd quarter"));
  w.sport = Sport::BASEBALL;
  CHECK_EQ(ha_period_name(w, 11), std::string("11th inning"));
  CHECK_EQ(ha_period_name(w, 12), std::string("12th inning"));
  CHECK_EQ(ha_period_name(w, 22), std::string("22nd inning"));

  // Each sport's breaks.
  HaTracker h;
  GameSnapshot hk = live(1, 0);
  hk.sport = Sport::HOCKEY;
  hk.period = 1;
  h.update(hk, c);
  hk.short_detail = "End of 1st";
  CHECK_EQ(h.update(hk, c)[0].period_name, std::string("1st period"));
  HaTracker bk;
  GameSnapshot nb = live(40, 38);
  nb.sport = Sport::BASKETBALL;
  nb.nba.regulation = 2;
  nb.period = 1;
  bk.update(nb, c);
  nb.nba.phase = Phase::HALFTIME;
  CHECK_EQ(bk.update(nb, c)[0].period_name, std::string("1st half"));
  HaTracker mb;
  GameSnapshot ml = live(2, 1);
  ml.sport = Sport::BASEBALL;
  ml.period = 3;
  ml.mlb.half = Half::BOTTOM;
  mb.update(ml, c);
  ml.mlb.half = Half::MID;
  CHECK(mb.update(ml, c).empty());  // the middle of an inning isn't its end
  ml.mlb.half = Half::END;
  CHECK_EQ(mb.update(ml, c)[0].period_name, std::string("3rd inning"));
  ml.period = 4;
  ml.mlb.half = Half::TOP;
  CHECK(mb.update(ml, c).empty());
  HaTracker sc;
  GameSnapshot fc = live(0, 1);
  fc.sport = Sport::SOCCER;
  fc.period = 1;
  sc.update(fc, c);
  fc.soc.status = "STATUS_HALFTIME";
  CHECK_EQ(sc.update(fc, c)[0].period_name, std::string("1st half"));

  // A restart at halftime: that break is already over as far as the
  // events go, and the 3rd quarter's start brings nothing.
  HaTracker r;
  GameSnapshot half = live(10, 7);
  half.period = 2;
  half.short_detail = "Halftime";
  CHECK(r.update(half, c).empty());
  CHECK(r.update(half, c).empty());
  half.period = 3;
  half.short_detail = "15:00 - 3rd";
  CHECK(r.update(half, c).empty());

  // Live games: nobody's team, so my_team is false all through.
  HaTracker n;
  HaContext nc = ha_ctx();
  nc.neutral = true;
  n.update(live(0, 0, GameState::PRE), nc);
  e = n.update(live(3, 0), nc);
  CHECK_EQ(kinds(e), std::string("start,score,lead_change"));
  for (const auto &x : e)
    CHECK(!x.my_team);
}

// A period no game gets to, from ESPN in the middle of a live game: a few
// events at most, none for a period below 1, and the game goes on after it.
static void test_ha_wild_period() {
  auto read = [](long long period) {
    const std::string body =
        R"({"events":[{"id":"5","date":"2026-10-24T18:00Z","status":{"period":)" + std::to_string(period) +
        R"(,"type":{"state":"in"}},"competitions":[{"competitors":[)"
        R"({"id":"9","homeAway":"home","score":"1","team":{"id":"9","abbreviation":"III"}},)"
        R"({"id":"10","homeAway":"away","score":"0","team":{"id":"10","abbreviation":"JJJ"}}]}]}]})";
    GameSnapshot g;
    CHECK(parse_scoreboard(body, "5", 9, g));
    CHECK(g.state == GameState::IN);
    return g;
  };
  CHECK_EQ(read(26).period, 26);  // the longest major league ball game
  CHECK_EQ(read(99).period, 99);
  for (long long wild : {100LL, 20000LL, 2147483647LL, 9999999999LL, -2LL, -2147483648LL}) {
    CHECK_EQ(read(wild).period, 0);
    // One bad read: held as an old copy, and nothing is said twice.
    HaContext c = ha_ctx();
    HaTracker t;
    t.update(read(2), c);
    CHECK(t.update(read(wild), c).empty());
    CHECK(t.update(read(2), c).empty());
    CHECK_EQ(kinds(t.update(read(3), c)), std::string("period"));
    // One that stays past the hold, then the real period again.
    CHECK(t.update(read(wild), c).empty());
    c.mono_ms = kHaStepBackHoldS * 1000;
    CHECK(t.update(read(wild), c).empty());
    CHECK(t.update(read(3), c).empty());  // the 1st and 2nd were said before it
    auto e = t.update(read(4), c);
    CHECK_EQ(kinds(e), std::string("period"));
    CHECK_EQ(e[0].period, 3);
    // The first read of the game: what was over by then stays unsaid.
    HaTracker first;
    CHECK(first.update(read(wild), c).empty());
    CHECK(first.update(read(4), c).empty());
    e = first.update(read(5), c);
    CHECK_EQ(kinds(e), std::string("period"));
    CHECK_EQ(e[0].period, 4);
    // Followed since before the start, so the 1st did end since.
    HaTracker early;
    GameSnapshot pre = read(0);
    pre.state = GameState::PRE;
    early.update(pre, c);
    CHECK_EQ(kinds(early.update(read(wild), c)), std::string("start"));
    e = early.update(read(2), c);
    CHECK_EQ(kinds(e), std::string("period"));
    CHECK_EQ(e[0].period, 1);
  }
  // A period inside the limit but far ahead: the latest ones only, once.
  HaContext c = ha_ctx();
  HaTracker far;
  far.update(read(1), c);
  auto e = far.update(read(99), c);
  CHECK_EQ(e.size(), (size_t) kHaPeriodsAtOnce);
  CHECK_EQ(e.front().period, 90);
  CHECK_EQ(e.back().period, 98);
  CHECK(far.update(read(99), c).empty());
}

// A ball game suspended in the 5th and played on later: the four innings
// before that were over when the panel first saw it, so none is an event.
static void test_ha_suspended_resumes() {
  auto inning = [](int period, Half half, GameState state) {
    GameSnapshot g = live(3, 1, state);
    g.sport = Sport::BASEBALL;
    g.period = period;
    g.mlb.half = half;
    g.completed = false;
    return g;
  };
  const GameSnapshot off = inning(5, Half::TOP, GameState::POST);
  const GameSnapshot on = inning(5, Half::TOP, GameState::IN);
  // First seen suspended, or before the start and then not until it was.
  for (bool seen_before : {false, true}) {
    HaTracker t;
    if (seen_before) {
      GameSnapshot pre = inning(0, Half::TOP, GameState::PRE);
      pre.team_score = pre.opp_score = 0;
      CHECK(t.update(pre, ha_ctx()).empty());
    }
    CHECK(t.update(off, ha_ctx()).empty());
    CHECK(t.update(on, ha_ctx(3600)).empty());  // held as an old copy
    CHECK(t.update(on, ha_ctx(3600 + kHaStepBackHoldS)).empty());
    CHECK(t.update(inning(5, Half::BOTTOM, GameState::IN), ha_ctx(4000)).empty());
    auto e = t.update(inning(5, Half::END, GameState::IN), ha_ctx(4300));
    CHECK_EQ(kinds(e), std::string("period"));
    CHECK_EQ(e.empty() ? 0 : e[0].period, 5);
    CHECK(t.update(inning(6, Half::TOP, GameState::IN), ha_ctx(4400)).empty());
  }
  // The 5th ends while the resumed game is still held: it goes out after.
  for (bool seen_before : {false, true}) {
    HaTracker t;
    if (seen_before) {
      GameSnapshot pre = inning(0, Half::TOP, GameState::PRE);
      pre.team_score = pre.opp_score = 0;
      CHECK(t.update(pre, ha_ctx()).empty());
    }
    CHECK(t.update(off, ha_ctx()).empty());
    // A moment live and off again counts for nothing later.
    CHECK(t.update(inning(4, Half::TOP, GameState::IN), ha_ctx(600)).empty());
    CHECK(t.update(off, ha_ctx(610)).empty());
    CHECK(t.update(inning(0, Half::TOP, GameState::IN), ha_ctx(3590)).empty());  // no period yet
    CHECK(t.update(on, ha_ctx(3600)).empty());
    CHECK(t.update(inning(5, Half::END, GameState::IN), ha_ctx(3660)).empty());
    auto e = t.update(inning(6, Half::TOP, GameState::IN), ha_ctx(3600 + kHaStepBackHoldS));
    CHECK_EQ(kinds(e), std::string("period"));
    CHECK_EQ(e.empty() ? 0 : e[0].period, 5);
  }
  // An old copy from before the stop comes first: its innings were over too.
  {
    HaTracker t;
    CHECK(t.update(off, ha_ctx()).empty());
    CHECK(t.update(inning(4, Half::TOP, GameState::IN), ha_ctx(3600)).empty());
    CHECK(t.update(on, ha_ctx(3610)).empty());
    CHECK(t.update(on, ha_ctx(3600 + kHaStepBackHoldS)).empty());
    auto e = t.update(inning(5, Half::END, GameState::IN), ha_ctx(3900));
    CHECK_EQ(kinds(e), std::string("period"));
    CHECK_EQ(e.empty() ? 0 : e[0].period, 5);
  }
  // Followed live up to the stop, the count carries on where it was.
  HaTracker t;
  t.update(inning(4, Half::END, GameState::IN), ha_ctx());
  CHECK(t.update(off, ha_ctx(300)).empty());
  CHECK(t.update(on, ha_ctx(3600)).empty());
  auto e = t.update(inning(6, Half::TOP, GameState::IN), ha_ctx(3600 + kHaStepBackHoldS));
  CHECK_EQ(kinds(e), std::string("period"));
  CHECK_EQ(e.empty() ? 0 : e[0].period, 5);
}

// The scan for live games and the ticker rate a game with such a period like
// one with none, not like overtime.
static void test_wild_period_interest() {
  auto body = [](long long period) {
    return R"({"events":[{"id":"5","date":"2026-10-24T18:00Z","status":{"clock":600,"period":)" +
           std::to_string(period) +
           R"(,"type":{"state":"in","shortDetail":"10:00 - 1st"}},"competitions":[{"competitors":[)"
           R"({"id":"9","homeAway":"home","score":"7","team":{"id":"9","abbreviation":"III"}},)"
           R"({"id":"10","homeAway":"away","score":"0","team":{"id":"10","abbreviation":"JJJ"}}]}]}]})";
  };
  auto scan = [&](long long period) {
    LiveList games;
    std::string doc = body(period);
    CHECK(parse_live_games(doc, games));
    CHECK_EQ(games.size(), (size_t) 1);
    return games.empty() ? -1 : (int) games[0].period;
  };
  auto strip = [&](long long period) {
    StripList games;
    std::string doc = body(period);
    CHECK(parse_strip_day(doc, (uint8_t) League::NFL, games));
    CHECK_EQ(games.size(), (size_t) 1);
    return games.empty() ? -1 : (int) games[0].interest;
  };
  CHECK_EQ(scan(5), 5);
  CHECK(strip(5) > strip(0));  // overtime does rate higher
  for (long long wild : {100LL, 20000LL, 2147483647LL, -2LL}) {
    CHECK_EQ(scan(wild), 0);
    CHECK_EQ(strip(wild), strip(0));
  }
}

// The reminder before the start goes by the clock.
static void test_ha_pregame() {
  const int64_t kick = 1790000000;
  GameSnapshot p = live(0, 0, GameState::PRE);
  p.kickoff_epoch = kick;
  HaContext c = ha_ctx();
  c.pregame_minutes = 15;
  c.now_epoch = kick - 3600;
  HaTracker t;
  CHECK(t.update(p, c).empty());
  c.now_epoch = kick - 16 * 60;
  CHECK(t.update(p, c).empty());
  c.now_epoch = kick - 15 * 60;
  auto e = t.update(p, c);
  CHECK_EQ(kinds(e), std::string("pregame"));
  CHECK_EQ(e[0].minutes, 15);
  CHECK(e[0].my_team);
  c.now_epoch = kick - 14 * 60;
  CHECK(t.update(p, c).empty());  // once
  // A panel that starts inside the window has missed it: nothing, even
  // though the reminder never went out (it may have, before the restart).
  HaTracker r;
  c.now_epoch = kick - 10 * 60;
  CHECK(r.update(p, c).empty());
  c.now_epoch = kick - 9 * 60;
  CHECK(r.update(p, c).empty());
  // No time yet, no clock, a reminder of 0 or a kickoff to be decided: none.
  HaTracker z;
  c.now_epoch = kick - 3600;
  z.update(p, c);
  c.pregame_minutes = 0;
  c.now_epoch = kick - 60;
  CHECK(z.update(p, c).empty());
  HaTracker tbd;
  GameSnapshot q = p;
  q.time_tbd = true;
  c.pregame_minutes = 15;
  c.now_epoch = kick - 3600;
  tbd.update(q, c);
  c.now_epoch = kick - 60;
  CHECK(tbd.update(q, c).empty());
  HaTracker clock;
  c.now_epoch = 0;
  clock.update(p, c);
  CHECK(clock.update(p, c).empty());
  // A restart inside the window with the clock arriving on the second tick:
  // still nothing, the decision waited for the clock.
  HaTracker late;
  c.now_epoch = 0;
  CHECK(late.update(p, c).empty());
  c.now_epoch = kick - 10 * 60;
  CHECK(late.update(p, c).empty());
  c.now_epoch = kick - 9 * 60;
  CHECK(late.update(p, c).empty());
  // The clock arriving an hour out leaves the reminder to come.
  HaTracker early;
  c.now_epoch = 0;
  CHECK(early.update(p, c).empty());
  c.now_epoch = kick - 3600;
  CHECK(early.update(p, c).empty());
  c.now_epoch = kick - 15 * 60;
  CHECK_EQ(kinds(early.update(p, c)), std::string("pregame"));
  // A rounded-up minute: 14 min 10 s to go reads 15.
  HaTracker up;
  c.now_epoch = kick - 3600;
  up.update(p, c);
  c.now_epoch = kick - 14 * 60 - 10;
  CHECK_EQ(up.update(p, c)[0].minutes, 15);
}

// Old copies of the document from ESPN's cache never repeat an event.
static void test_ha_events_stale() {
  HaTracker t;
  GameSnapshot g = live(14, 10);
  g.period = 3;
  t.update(g, ha_ctx(100));
  GameSnapshot old = live(7, 10);
  old.period = 2;
  CHECK(t.update(old, ha_ctx(110)).empty());
  CHECK(t.update(g, ha_ctx(120)).empty());  // back to where it was: nothing again
  g.team_score = 17;
  auto e = t.update(g, ha_ctx(130));
  CHECK_EQ(kinds(e), std::string("score"));
  CHECK_EQ(e[0].points, 3);
  // A final, then an old live copy, then the final again: one final.
  g.state = GameState::POST;
  g.completed = true;
  CHECK_EQ(kinds(t.update(g, ha_ctx(140))), std::string("final"));
  GameSnapshot live_copy = g;
  live_copy.state = GameState::IN;
  live_copy.completed = false;
  CHECK(t.update(live_copy, ha_ctx(150)).empty());
  CHECK(t.update(g, ha_ctx(160)).empty());
  // A correction that holds becomes the last read, without an event, and
  // the score after it counts from there.
  HaTracker c;
  GameSnapshot r = live(7, 0);
  c.update(r, ha_ctx(0));
  r.team_score = 0;
  CHECK(c.update(r, ha_ctx(10)).empty());
  CHECK(c.update(r, ha_ctx(10 + kHaStepBackHoldS - 1)).empty());
  CHECK(c.update(r, ha_ctx(10 + kHaStepBackHoldS)).empty());
  r.team_score = 3;
  e = c.update(r, ha_ctx(200));
  CHECK_EQ(kinds(e), std::string("score,lead_change"));
  CHECK_EQ(e[0].points, 3);
  CHECK_EQ(e[0].play, std::string("field_goal"));
  // A second step back right after one held waits its own 90 s.
  r.team_score = 0;
  CHECK(c.update(r, ha_ctx(210)).empty());
  r.team_score = 3;
  CHECK(c.update(r, ha_ctx(220)).empty());  // not taken: the score stayed 3
  r.team_score = 6;
  CHECK_EQ(c.update(r, ha_ctx(230))[0].points, 3);
  // A step back that comes and goes starts its wait again next time.
  HaTracker w;
  GameSnapshot s = live(7, 0);
  w.update(s, ha_ctx(0));
  s.team_score = 0;
  w.update(s, ha_ctx(10));
  s.team_score = 7;
  w.update(s, ha_ctx(20));
  s.team_score = 0;
  w.update(s, ha_ctx(10 + kHaStepBackHoldS));
  s.team_score = 7;
  CHECK(w.update(s, ha_ctx(11 + kHaStepBackHoldS)).empty());
  // The hold keeps counting across the millis() wrap after 49.7 days.
  HaTracker wr;
  GameSnapshot x = live(7, 0);
  HaContext at = ha_ctx();
  at.mono_ms = 0xFFFFFFFFu - 10000;
  wr.update(x, at);
  x.team_score = 0;
  CHECK(wr.update(x, at).empty());
  at.mono_ms = 5000;  // 15 s on, past the wrap: still held
  CHECK(wr.update(x, at).empty());
  x.team_score = 7;
  at.mono_ms = 6000;
  CHECK(wr.update(x, at).empty());  // the old copy went away, the 7 never counted twice
}

// What comes while a score is being taken back goes out once the 90 s are up.
static void test_ha_events_after_correction() {
  // A goal ruled out, then full time: one final, a draw.
  HaTracker t;
  t.update(live(2, 1), ha_ctx(0));
  CHECK(t.update(live(1, 1), ha_ctx(10)).empty());
  GameSnapshot over = live(1, 1, GameState::POST);
  CHECK(t.update(over, ha_ctx(70)).empty());
  auto e = t.update(over, ha_ctx(110));
  CHECK_EQ(kinds(e), std::string("final"));
  CHECK_EQ(e.empty() ? std::string() : e[0].result, std::string("draw"));
  CHECK(t.update(over, ha_ctx(120)).empty());

  // A touchdown overturned, then a field goal.
  HaTracker f;
  f.update(live(6, 7), ha_ctx(0));
  CHECK(f.update(live(0, 7), ha_ctx(10)).empty());
  CHECK(f.update(live(3, 7), ha_ctx(60)).empty());
  e = f.update(live(3, 7), ha_ctx(110));
  CHECK_EQ(kinds(e), std::string("score"));
  CHECK_EQ(e.empty() ? 0 : e[0].points, 3);
  CHECK_EQ(e.empty() ? std::string() : std::string(e[0].play), std::string("field_goal"));
  CHECK(f.update(live(3, 7), ha_ctx(120)).empty());

  // A touchdown overturned and a field goal in the same read, 6-7 straight
  // to 3-7: the field goal goes out when the 90 s are up.
  HaTracker fg;
  fg.update(live(0, 7), ha_ctx(0));
  CHECK_EQ(kinds(fg.update(live(6, 7), ha_ctx(10))), std::string("score"));
  CHECK(fg.update(live(3, 7), ha_ctx(20)).empty());
  CHECK(fg.update(live(3, 7), ha_ctx(60)).empty());
  e = fg.update(live(3, 7), ha_ctx(20 + kHaStepBackHoldS));
  CHECK_EQ(kinds(e), std::string("score"));
  CHECK_EQ(e.empty() ? 0 : e[0].points, 3);
  CHECK_EQ(e.empty() ? std::string() : std::string(e[0].play), std::string("field_goal"));
  CHECK(fg.update(live(3, 7), ha_ctx(130)).empty());
  // The same with the extra point already in: 7-7 straight to 3-7.
  HaTracker fg7;
  fg7.update(live(0, 7), ha_ctx(0));
  fg7.update(live(7, 7), ha_ctx(10));
  fg7.update(live(3, 7), ha_ctx(20));
  e = fg7.update(live(3, 7), ha_ctx(20 + kHaStepBackHoldS));
  CHECK_EQ(e.empty() ? 0 : e[0].points, 3);
  // Not a touchdown's points: a two-point try taken off (8 to 6) is the
  // same touchdown, never a second one.
  HaTracker try2;
  try2.update(live(0, 7), ha_ctx(0));
  try2.update(live(8, 7), ha_ctx(10));
  try2.update(live(6, 7), ha_ctx(20));
  CHECK(try2.update(live(6, 7), ha_ctx(20 + kHaStepBackHoldS)).empty());
  // A basket's points corrected (a three made a two, 50 to 49) is the same
  // basket: nothing more.
  HaTracker three;
  GameSnapshot hoop = live(47, 40);
  hoop.sport = Sport::BASKETBALL;
  three.update(hoop, ha_ctx(0));
  hoop.team_score = 50;
  CHECK_EQ(kinds(three.update(hoop, ha_ctx(10))), std::string("score"));
  hoop.team_score = 49;
  three.update(hoop, ha_ctx(20));
  CHECK(three.update(hoop, ha_ctx(20 + kHaStepBackHoldS)).empty());

  // A touchdown overturned, then a new one back to the same score inside the
  // 90 s. A football play id is the game's id and a running number (game
  // "1" here, so 1102 is its 102nd play). A lower read with a play after the
  // touchdown's is no old copy, so the new touchdown goes out when the 90 s
  // are up.
  HaTracker td;
  GameSnapshot p = live(0, 7);
  p.play_id = 1101;
  td.update(p, ha_ctx(0));
  p.team_score = 6;
  p.play_id = 1102;  // the touchdown
  CHECK_EQ(kinds(td.update(p, ha_ctx(10))), std::string("score"));
  p.team_score = 0;  // overturned, the same play
  CHECK(td.update(p, ha_ctx(20)).empty());
  p.play_id = 1103;  // the next snap, at 0-7
  CHECK(td.update(p, ha_ctx(40)).empty());
  p.team_score = 6;
  p.play_id = 1105;  // the new touchdown, a minute on
  CHECK(td.update(p, ha_ctx(60)).empty());
  e = td.update(p, ha_ctx(20 + kHaStepBackHoldS));
  CHECK_EQ(kinds(e), std::string("score"));
  CHECK_EQ(e.empty() ? 0 : e[0].points, 6);
  CHECK_EQ(e.empty() ? std::string() : std::string(e[0].play), std::string("touchdown"));
  CHECK(td.update(p, ha_ctx(120)).empty());
  p.team_score = 7;
  CHECK_EQ(kinds(td.update(p, ha_ctx(130))), std::string("score,lead_change"));
  // The same touchdown read from an old copy of the document, which shows an
  // earlier play, then back: nothing again, even with a later play by then.
  HaTracker old_copy;
  GameSnapshot q = live(0, 7);
  q.play_id = 1101;
  old_copy.update(q, ha_ctx(0));
  q.team_score = 6;
  q.play_id = 1102;
  old_copy.update(q, ha_ctx(10));
  GameSnapshot was = live(0, 7);
  was.play_id = 1101;
  CHECK(old_copy.update(was, ha_ctx(20)).empty());
  q.play_id = 1104;  // the kickoff
  CHECK(old_copy.update(q, ha_ctx(30)).empty());
  CHECK(old_copy.update(q, ha_ctx(30 + kHaStepBackHoldS)).empty());
  // ESPN posted the touchdown's play a read before its points, and the panel
  // missed that read: an old copy then shows the touchdown's own play at
  // 0-7. Nothing again.
  HaTracker skipped;
  GameSnapshot r = live(0, 7);
  r.play_id = 1101;
  skipped.update(r, ha_ctx(0));
  r.team_score = 6;
  r.play_id = 1102;
  CHECK_EQ(kinds(skipped.update(r, ha_ctx(20))), std::string("score"));
  GameSnapshot early_copy = live(0, 7);
  early_copy.play_id = 1102;
  CHECK(skipped.update(early_copy, ha_ctx(30)).empty());
  CHECK(skipped.update(r, ha_ctx(40)).empty());
  CHECK(skipped.update(r, ha_ctx(30 + kHaStepBackHoldS)).empty());
  // Another sport's play ids aren't in posting order: the same reads in
  // basketball, with ids that only look later, keep the old copy rule.
  HaTracker hoops;
  GameSnapshot b2 = live(40, 47);
  b2.sport = Sport::BASKETBALL;
  b2.play_id = 1101;
  hoops.update(b2, ha_ctx(0));
  b2.team_score = 43;
  b2.play_id = 1102;
  hoops.update(b2, ha_ctx(10));
  GameSnapshot b_old = b2;
  b_old.team_score = 40;
  b_old.play_id = 1105;
  CHECK(hoops.update(b_old, ha_ctx(20)).empty());
  CHECK(hoops.update(b2, ha_ctx(30)).empty());
  CHECK(hoops.update(b2, ha_ctx(20 + kHaStepBackHoldS)).empty());
  // A college id that isn't the game's id and a number (ESPN gives some
  // negative ones) tells nothing either.
  HaTracker neg;
  GameSnapshot n1 = live(0, 7);
  n1.play_id = -89356481;
  neg.update(n1, ha_ctx(0));
  n1.team_score = 6;
  n1.play_id = -89356470;
  neg.update(n1, ha_ctx(10));
  GameSnapshot n_low = n1;
  n_low.team_score = 0;
  n_low.play_id = -89356400;
  CHECK(neg.update(n_low, ha_ctx(20)).empty());
  CHECK(neg.update(n1, ha_ctx(30)).empty());
  CHECK(neg.update(n1, ha_ctx(20 + kHaStepBackHoldS)).empty());

  // The same, read from the other side when the 90 s are up.
  HaTracker o;
  o.update(live(6, 7), ha_ctx(0));
  o.update(live(0, 7), ha_ctx(10));
  GameSnapshot theirs = live(7, 3);
  std::swap(theirs.team_abbr, theirs.opp_abbr);
  e = o.update(theirs, ha_ctx(110));
  CHECK_EQ(kinds(e), std::string("score"));
  CHECK_EQ(e.empty() ? std::string() : e[0].team, std::string("DAL"));
  CHECK_EQ(e.empty() ? 0 : e[0].points, 3);

  // A basket at the buzzer waved off: the lower score and the final are the
  // same read.
  HaTracker b;
  b.update(live(78, 77), ha_ctx(0));
  over = live(76, 77, GameState::POST);
  CHECK(b.update(over, ha_ctx(10)).empty());
  e = b.update(over, ha_ctx(100));
  CHECK_EQ(kinds(e), std::string("final"));
  CHECK_EQ(e.empty() ? std::string() : e[0].result, std::string("loss"));
  CHECK(b.update(over, ha_ctx(110)).empty());

  // A final already sent, its score corrected later: no second one.
  HaTracker d;
  d.update(live(78, 77), ha_ctx(0));
  CHECK_EQ(kinds(d.update(live(78, 77, GameState::POST), ha_ctx(10))), std::string("final"));
  CHECK(d.update(over, ha_ctx(20)).empty());
  CHECK(d.update(over, ha_ctx(110)).empty());
  CHECK(d.update(over, ha_ctx(120)).empty());

  // Both scores taken back, one after the other: nothing to send.
  HaTracker two;
  two.update(live(2, 1), ha_ctx(0));
  CHECK(two.update(live(1, 1), ha_ctx(10)).empty());
  CHECK(two.update(live(1, 0), ha_ctx(60)).empty());
  CHECK(two.update(live(1, 0), ha_ctx(110)).empty());
  CHECK_EQ(kinds(two.update(live(2, 0), ha_ctx(120))), std::string("score"));
}

// The fields Home Assistant and the webhook get, and the sensors' words.
static void test_ha_fields() {
  HaTracker t;
  HaContext c = ha_ctx();
  t.update(live(0, 0), c);
  auto e = t.update(live(7, 0), c);
  HaFields f = ha_event_fields(e[0]);
  std::string keys;
  for (const auto &kv : f)
    keys += std::string(kv.first) + "=" + kv.second.c_str() + ";";
  CHECK_EQ(keys, std::string("kind=score;league=nfl;sport=football;team=DAL;opponent=PHI;team_score=7;"
                             "opponent_score=0;my_team=true;team_color=#002A5C;team_rgb=0,42,92;"
                             "opponent_color=#004C54;opponent_rgb=0,76,84;game_id=1;play=touchdown;points=7;"));
  f = ha_event_fields(e[1]);
  CHECK_EQ(std::string(f.back().first), std::string("previous_leader"));
  CHECK_EQ(std::string(ha_webhook_json(e[0], "gameday-\"x\"").c_str()),
           std::string("{\"event\":\"gameday_score\",\"panel\":\"gameday-\\\"x\\\"\",\"kind\":\"score\","
                       "\"league\":\"nfl\",\"sport\":\"football\",\"team\":\"DAL\",\"opponent\":\"PHI\","
                       "\"team_score\":\"7\",\"opponent_score\":\"0\",\"my_team\":\"true\","
                       "\"team_color\":\"#002A5C\",\"team_rgb\":\"0,42,92\",\"opponent_color\":\"#004C54\","
                       "\"opponent_rgb\":\"0,76,84\",\"game_id\":\"1\",\"play\":\"touchdown\",\"points\":\"7\"}"));
  CHECK_EQ(ha_kind_name(HaKind::TEST), std::string("test"));
  CHECK_EQ(ha_rgb("#FFb612"), (uint32_t) 0xFFB612);
  CHECK_EQ(ha_rgb(""), (uint32_t) 0xFFFFFF);
  CHECK_EQ(ha_rgb("12345"), (uint32_t) 0xFFFFFF);
  CHECK_EQ(ha_rgb("zz0000"), (uint32_t) 0xFFFFFF);
  std::string esc;
  ha_json_escape(esc, std::string("a\\b\n"));
  CHECK_EQ(esc, std::string("a\\\\b\\u000a"));

  // The Period and Game Clock sensors.
  GameSnapshot g = live(3, 0);
  g.period = 2;
  g.display_clock = "4:32";
  g.short_detail = "4:32 - 2nd";
  CHECK_EQ(ha_period_text(g), std::string("2nd quarter"));
  CHECK_EQ(ha_clock_text(g), std::string("4:32"));
  g.short_detail = "Halftime";
  CHECK_EQ(ha_period_text(g), std::string("Halftime"));
  CHECK_EQ(ha_clock_text(g), std::string(""));
  g.state = GameState::POST;
  g.completed = true;
  CHECK_EQ(ha_period_text(g), std::string("Final"));
  CHECK_EQ(ha_clock_text(g), std::string(""));
  g.state = GameState::PRE;
  CHECK_EQ(ha_period_text(g), std::string(""));
  g = live(1, 0);
  g.sport = Sport::BASEBALL;
  g.period = 5;
  g.mlb.half = Half::TOP;
  CHECK_EQ(ha_period_text(g), std::string("Top of the 5th"));
  CHECK_EQ(ha_clock_text(g), std::string(""));
  g.sport = Sport::HOCKEY;
  g.period = 1;
  g.short_detail = "End of 1st";
  CHECK_EQ(ha_period_text(g), std::string("End of 1st"));

  // The webhook's address and the reminder's lead.
  {
    const std::string wrong = "http://192.0.2.1/x", right = "http://192.168.1.20:1880/gameday";
    // A test post to the wrong address times out after the right one was
    // saved: still "Nothing posted yet".
    HookPosts p;
    p.result(wrong, right, 0);
    CHECK_EQ(p.status, -1);
    // Nor does a good answer from the old address pass for the new one's.
    p.result(wrong, right, 200);
    CHECK_EQ(p.status, -1);
    CHECK_EQ(p.sent, 0u);
    // Turned off with a post on its way.
    p.result(wrong, "", 200);
    CHECK_EQ(p.status, -1);
    // No memory for the task that posts: the event is lost and the page
    // hears of it, where it said "Nothing posted yet".
    p.not_started();
    CHECK_EQ(p.status, 0);
    CHECK(!p.started);
    CHECK_EQ(p.dropped, 1u);
    CHECK_EQ(p.sent, 0u);
    // The address's own posts: delivered, an error, no answer.
    p.result(right, right, 204);
    CHECK_EQ(p.status, 204);
    CHECK(p.started);
    CHECK_EQ(p.sent, 1u);
    p.result(right, right, 500);
    CHECK_EQ(p.status, 500);
    p.result(right, right, 0);
    CHECK_EQ(p.status, 0);
    CHECK(p.started);
    CHECK_EQ(p.sent, 1u);
    CHECK_EQ(p.dropped, 1u);
  }
  CHECK(hook_url_ok(""));
  CHECK(hook_url_ok("http://192.168.1.20:1880/gameday"));
  CHECK(hook_url_ok("http://homeassistant.local:8123/api/webhook/gameday-abc"));
  CHECK(!hook_url_ok("https://example.com/hook"));
  CHECK(!hook_url_ok("http://"));
  CHECK(!hook_url_ok("http:///path"));
  CHECK(!hook_url_ok("http://:8080/hook"));
  CHECK(!hook_url_ok("ftp://192.168.1.20/"));
  CHECK(!hook_url_ok("192.168.1.20/hook"));
  CHECK(!hook_url_ok("http://exa mple.com/"));
  CHECK(!hook_url_ok("http://example.com/\xC3\xA9"));
  CHECK(!hook_url_ok("http://" + std::string(kHookUrlMax, 'a')));
  // A .local name is looked up over mDNS, by its name alone; the port stays
  // out of it.
  CHECK_EQ(hook_mdns_name("http://homeassistant.local:8123/api/webhook/x"), std::string("homeassistant"));
  CHECK_EQ(hook_mdns_name("http://HomeAssistant.LOCAL/"), std::string("HomeAssistant"));
  CHECK_EQ(hook_mdns_name("http://192.168.1.20:1880/gameday"), std::string(""));
  CHECK_EQ(hook_mdns_name("http://nas.home.arpa/hook"), std::string(""));
  CHECK_EQ(hook_mdns_name("http://.local/"), std::string(""));
  size_t hb = 0, he = 0;
  CHECK(hook_host_span("http://homeassistant.local:8123/api", hb, he));
  CHECK_EQ(hb, (size_t) 7);
  CHECK_EQ(he, (size_t) 26);
  CHECK(hook_host_span("http://192.168.1.20", hb, he));
  CHECK_EQ(he, (size_t) 19);
  CHECK(!hook_host_span("http:///x", hb, he));
  CHECK_EQ(clamp_pregame_minutes(-5), 0);
  CHECK_EQ(clamp_pregame_minutes(30), 30);
  CHECK_EQ(clamp_pregame_minutes(500), kPregameMax);
}

static void test_splash() {
  CHECK_EQ(decide_splash(live(0, 0), live(6, 0), true).text, std::string("TOUCHDOWN!"));
  CHECK_EQ(decide_splash(live(0, 0), live(7, 0), true).text, std::string("TOUCHDOWN!"));
  CHECK_EQ(decide_splash(live(0, 0), live(8, 0), true).text, std::string("TOUCHDOWN!"));
  CHECK_EQ(decide_splash(live(7, 0), live(10, 0), true).text, std::string("FIELD GOAL!"));
  CHECK_EQ(decide_splash(live(6, 0), live(7, 0), true).text, std::string("EXTRA POINT!"));
  CHECK_EQ(decide_splash(live(6, 0), live(8, 0), true).text, std::string("2-POINT!"));
  CHECK_EQ(decide_splash(live(0, 0), live(5, 0), true).text, std::string("SCORE!"));
  CHECK_EQ(decide_splash(live(0, 0), live(6, 0), true).color, (uint32_t) 0x002a5c);
  // Opponent
  CHECK_EQ(decide_splash(live(0, 0), live(0, 6), true).text, std::string("PHI TOUCHDOWN"));
  CHECK_EQ(decide_splash(live(0, 0), live(0, 3), true).text, std::string("PHI FIELD GOAL"));
  CHECK_EQ(decide_splash(live(0, 6), live(0, 7), true).text, std::string("PHI EXTRA POINT"));
  CHECK_EQ(decide_splash(live(0, 6), live(0, 8), true).text, std::string("PHI 2-POINT"));
  CHECK_EQ(decide_splash(live(0, 0), live(0, 6), true).color, (uint32_t) 0x004c54);
  CHECK_EQ(decide_splash(live(0, 0), live(0, 6), false).text, std::string(""));
  // Both scored between polls: ours wins
  CHECK_EQ(decide_splash(live(0, 0), live(7, 3), true).text, std::string("TOUCHDOWN!"));
  // No splash cases
  CHECK_EQ(decide_splash(GameSnapshot{}, live(7, 0), true).text, std::string(""));  // boot mid-game
  CHECK_EQ(decide_splash(live(0, 0, GameState::PRE), live(7, 0), true).text, std::string(""));
  CHECK_EQ(decide_splash(live(7, 0), live(7, 0), true).text, std::string(""));
  CHECK_EQ(decide_splash(live(7, 0), live(0, 0), true).text, std::string(""));  // correction
  GameSnapshot other = live(0, 0);
  other.event_id = "2";
  CHECK_EQ(decide_splash(other, live(7, 0), true).text, std::string(""));
  // Victory
  CHECK_EQ(decide_splash(live(21, 20), live(21, 20, GameState::POST), true).text, std::string("DAL WINS!"));
  CHECK_EQ(decide_splash(live(20, 21), live(20, 21, GameState::POST), true).text, std::string(""));
  CHECK_EQ(decide_splash(live(21, 20, GameState::POST), live(21, 20, GameState::POST), true).text, std::string(""));
  // Suspended or canceled mid-game: post, but no winner
  GameSnapshot halted = live(21, 20, GameState::POST);
  halted.completed = false;
  halted.short_detail = "Suspended";
  CHECK_EQ(decide_splash(live(21, 20), halted, true).text, std::string(""));
  CHECK_EQ(decide_splash(live(20, 21), halted, true, true).text, std::string(""));
}

static void test_status_text() {
  TickerOptions all;
  GameSnapshot s = live(24, 24);
  s.down_distance = "3rd & 10 at BOIS 25";
  s.short_detail = "15:00 - 4th";
  s.last_play = "End of 3rd quarter.";
  CHECK_EQ(status_text(s, all, ""), std::string("3rd & 10 at BOIS 25 | 15:00 - 4th | End of 3rd quarter."));
  TickerOptions no_clock = all;
  no_clock.clock = false;
  CHECK_EQ(status_text(s, no_clock, ""), std::string("3rd & 10 at BOIS 25 | End of 3rd quarter."));
  TickerOptions none;
  none.clock = none.down_distance = none.last_play = false;
  CHECK_EQ(status_text(s, none, ""), std::string("15:00 - 4th"));
  // Baseball's and soccer's switches don't touch football's.
  TickerOptions others_off = all;
  others_off.baseball_count = others_off.soccer_stats = false;
  CHECK_EQ(status_text(s, others_off, ""), status_text(s, all, ""));
  // Long play is truncated
  s.last_play = std::string(200, 'x');
  TickerOptions only_play;
  only_play.clock = only_play.down_distance = false;
  std::string t = status_text(s, only_play, "");
  CHECK_EQ(t.size(), (size_t) 160);
  CHECK(t.substr(157) == "...");
  // and never in the middle of a letter: one that ends at byte 157 stays
  // whole, one that runs over it goes.
  const std::string rest(40, 'y');
  s.last_play = std::string(155, 'x') + "\xC3\xA9" + rest;  // é
  CHECK_EQ(status_text(s, only_play, ""), std::string(155, 'x') + "\xC3\xA9...");
  s.last_play = std::string(156, 'x') + "\xC3\xA9" + rest;
  CHECK_EQ(status_text(s, only_play, ""), std::string(156, 'x') + "...");
  s.last_play = std::string(155, 'x') + "\xE2\x80\x99" + rest;  // a curly apostrophe, three bytes
  CHECK_EQ(status_text(s, only_play, ""), std::string(155, 'x') + "...");
  // A scoring play's drive follows Last play; the win chance follows Odds.
  GameSnapshot sc = live(10, 7);
  sc.last_play = "G.Spetic field goal GOOD";
  sc.drive = "12 plays, 50 yards, 5:48";
  sc.team_win_pct = 72;
  CHECK_EQ(status_text(sc, only_play, ""),
           std::string("G.Spetic field goal GOOD | Drive: 12 plays, 50 yards, 5:48 | DAL 72% to win"));
  TickerOptions play_no_odds = only_play;
  play_no_odds.odds = false;
  CHECK_EQ(status_text(sc, play_no_odds, ""), std::string("G.Spetic field goal GOOD | Drive: 12 plays, 50 yards, 5:48"));
  TickerOptions odds_only = only_play;
  odds_only.last_play = false;
  CHECK_EQ(status_text(sc, odds_only, ""), std::string("DAL 72% to win"));
  sc.team_win_pct = 31;  // the other side is ahead in the model
  CHECK_EQ(win_chance(sc), std::string("PHI 69% to win"));
  sc.team_win_pct = 50;
  CHECK_EQ(win_chance(sc), std::string("DAL 50% to win"));
  sc.team_win_pct = -1;
  CHECK_EQ(status_text(sc, odds_only, ""), std::string("In Progress"));
  // Halftime
  GameSnapshot h = live(14, 7);
  h.short_detail = "Halftime";
  h.team_record = "2-0";
  h.opp_record = "1-1";
  CHECK_EQ(status_text(h, all, ""), std::string("Halftime | DAL 2-0 | PHI 1-1"));
  // Pre
  GameSnapshot p = live(0, 0, GameState::PRE);
  p.odds = "SEA -3.5";
  p.over_under = "44.5";
  p.tv = "NBC";
  p.venue = "Lumen Field";
  CHECK_EQ(status_text(p, all, "Wed 7:20 PM"), std::string("Wed 7:20 PM | SEA -3.5 | O/U 44.5 | NBC | Lumen Field"));
  TickerOptions no_odds = all;
  no_odds.odds = false;
  CHECK_EQ(status_text(p, no_odds, "Wed 7:20 PM"), std::string("Wed 7:20 PM | Lumen Field"));
  // A named game leads, and a venue that repeats the name is dropped
  p.game_name = "Super Bowl LX";
  CHECK_EQ(status_text(p, no_odds, "Sun 5:30 PM"), std::string("Super Bowl LX | Sun 5:30 PM | Lumen Field"));
  p.game_name = p.venue = "Rose Bowl";
  CHECK_EQ(status_text(p, no_odds, "Thu 3:00 PM"), std::string("Rose Bowl | Thu 3:00 PM"));
  // The playoff round leads the other sports' pre-game tickers too
  for (Sport sport : {Sport::BASEBALL, Sport::BASKETBALL, Sport::HOCKEY}) {
    GameSnapshot r;
    r.valid = true;
    r.sport = sport;
    r.state = GameState::PRE;
    r.team_abbr = "LAD";
    r.opp_abbr = "NYM";
    r.venue = "Dodger Stadium";
    r.game_name = "NLCS - Game 2";
    CHECK_EQ(status_text(r, no_odds, "Tue 7:08 PM"), std::string("NLCS - Game 2 | Tue 7:08 PM | Dodger Stadium"));
    r.game_name.clear();
    CHECK_EQ(status_text(r, no_odds, "Tue 7:08 PM"), std::string("Tue 7:08 PM | Dodger Stadium"));
  }
  // Leader lines: last name, yards with a comma, touchdowns when there are any
  CHECK_EQ(espn::detail::leader_line("D. Prescott", "129/192, 1381 YDS, 9 TD, 3 INT"), std::string("Prescott 1,381 yds 9 TD"));
  CHECK_EQ(espn::detail::leader_line("M. Penix Jr.", "52/77, 719 YDS, 3 TD, 1 INT"), std::string("Penix Jr. 719 yds 3 TD"));
  CHECK_EQ(espn::detail::leader_line("B. Robinson", "102 CAR, 580 YDS, 4 TD"), std::string("Robinson 580 yds 4 TD"));
  CHECK_EQ(espn::detail::leader_line("D. London", "27 REC, 488 YDS"), std::string("London 488 yds"));
  CHECK_EQ(espn::detail::leader_line("D. London", "27 REC, 488 YDS, 0 TD"), std::string("London 488 yds"));  // as the game card
  CHECK_EQ(espn::detail::leader_line("C. Gauthier", "2"), std::string(""));  // no yards: nothing to say
  CHECK_EQ(espn::detail::leader_line("", "100 YDS"), std::string(""));
  // ESPN writes the yards with no thousands separator today (pinned from the
  // recorded document below); one written "1,381" reads the same.
  CHECK_EQ(espn::detail::leader_line("D. Prescott", "129/192, 1,381 YDS, 9 TD, 3 INT"),
           std::string("Prescott 1,381 yds 9 TD"));
  CHECK_EQ(espn::detail::leader_line("D. Prescott", "12,345 YDS"), std::string("Prescott 12,345 yds"));
  CHECK_EQ(espn::detail::leader_line("D. Prescott", "-- YDS"), std::string(""));
  {
    std::string raw = slurp("fixtures/event_nfl_pre_dal.json");
    CHECK(raw.find("\"112/185, 1408 YDS, 10 TD, 3 INT\"") != std::string::npos);
  }
  // Pre-game on a single panel: both records after the kickoff, the leaders
  // after the odds, and the leaders switch takes only the leaders away
  GameSnapshot pr = live(0, 0, GameState::PRE);
  pr.team_record = "2-3";
  pr.opp_record = "3-2";
  pr.team_leader = "Prescott 1,381 yds 9 TD";
  pr.opp_leader = "Love 1,408 yds 10 TD";
  pr.venue = "Lambeau Field";
  CHECK_EQ(status_text(pr, no_odds, "Sun 7:20 PM"),
           std::string("Sun 7:20 PM | Prescott 1,381 yds 9 TD | Love 1,408 yds 10 TD | Lambeau Field"));
  TickerOptions narrow = no_odds;
  narrow.records = true;
  CHECK_EQ(status_text(pr, narrow, "Sun 7:20 PM"),
           std::string("Sun 7:20 PM | DAL 2-3, PHI 3-2 | Prescott 1,381 yds 9 TD | Love 1,408 yds 10 TD | Lambeau Field"));
  TickerOptions no_leaders = narrow;
  no_leaders.leaders = false;
  CHECK_EQ(status_text(pr, no_leaders, "Sun 7:20 PM"), std::string("Sun 7:20 PM | DAL 2-3, PHI 3-2 | Lambeau Field"));
  pr.opp_record = "";
  CHECK_EQ(status_text(pr, no_leaders, "Sun 7:20 PM"), std::string("Sun 7:20 PM | DAL 2-3 | Lambeau Field"));
  // Post
  GameSnapshot f = live(21, 20, GameState::POST);
  f.team_record = "3-0";
  f.opp_record = "2-1";
  CHECK_EQ(status_text(f, all, ""), std::string("Final | DAL 3-0 | PHI 2-1"));
  f.short_detail = "Final/OT";
  CHECK_EQ(status_text(f, all, ""), std::string("Final | DAL 3-0 | PHI 2-1"));
  // A side in the AP Top 25 has its rank in front of its abbreviation, in
  // the ticker and nowhere on the board. 99 (and anything outside 1 to 25)
  // is unranked.
  {
    GameSnapshot r = live(71, 76, GameState::POST);
    r.team_abbr = "ORE";
    r.opp_abbr = "ILL";
    r.team_record = "21-10";
    r.opp_record = "7-0";
    r.team_rank = 8;
    r.opp_rank = 19;
    CHECK_EQ(status_text(r, all, ""), std::string("Final | #8 ORE 21-10 | #19 ILL 7-0"));
    CHECK_EQ(espn::detail::ranked_teams(r), std::string("#8 ORE, #19 ILL"));
    r.short_detail = "Halftime";
    r.state = GameState::IN;
    CHECK_EQ(status_text(r, all, ""), std::string("Halftime | #8 ORE 21-10 | #19 ILL 7-0"));
    r.state = GameState::PRE;
    r.short_detail = "";
    r.team_rank = 99;
    r.opp_rank = 25;
    TickerOptions plain;
    plain.odds = false;
    plain.leaders = false;
    plain.records = true;
    CHECK_EQ(status_text(r, plain, "Sat 7:00 PM"), std::string("Sat 7:00 PM | ORE 21-10, #25 ILL 7-0"));
    CHECK_EQ(espn::detail::ranked_teams(r), std::string("#25 ILL"));
    // A wide board has the records under the logos, so its pre-game ticker
    // names the ranked side alone
    plain.records = false;
    CHECK_EQ(status_text(r, plain, "Sat 7:00 PM"), std::string("Sat 7:00 PM | #25 ILL"));
    plain.records = true;
    // A ranked side with no record yet is still named; an unranked one with
    // no record is left out as before
    r.team_record = "";
    r.opp_record = "";
    r.team_rank = 1;
    r.opp_rank = 26;
    CHECK_EQ(status_text(r, plain, "Sat 7:00 PM"), std::string("Sat 7:00 PM | #1 ORE"));
    r.team_rank = 0;
    CHECK_EQ(status_text(r, plain, "Sat 7:00 PM"), std::string("Sat 7:00 PM"));
    CHECK_EQ(espn::detail::ranked_teams(r), std::string(""));
  }
  // Postponed or canceled: post too, but never called a final
  GameSnapshot pp = live(0, 0, GameState::POST);
  pp.completed = false;
  pp.short_detail = "Postponed";
  pp.team_record = "3-0";
  pp.opp_record = "2-1";
  CHECK_EQ(status_text(pp, all, ""), std::string("Postponed | DAL 3-0 | PHI 2-1"));
  pp.short_detail = "Canceled";
  CHECK_EQ(status_text(pp, none, ""), std::string("Canceled | DAL 3-0 | PHI 2-1"));
  pp.short_detail = "";
  CHECK_EQ(status_text(pp, all, ""), std::string("Final | DAL 3-0 | PHI 2-1"));
  GameSnapshot nf;
  CHECK_EQ(status_text(nf, all, ""), std::string("No upcoming game"));
}

// The words for an empty board. "No upcoming game" (the empty answer) is only
// right once ESPN said so; until then a failed read is ESPN out of reach.
// A network that blocks the time server: the clock set from ESPN's Date
// header is read again once a day while no time server has answered this
// boot, and 5 minutes into a boot that kept the clock through a restart.
static void test_clock_reread() {
  CHECK_EQ(kClockRereadMs, (uint32_t) 86400000);
  ClockReread c;
  // The boot that set the clock from the header at 40 s.
  c.clock_set = true;
  c.read = true;
  c.up_ms = 40000;
  c.since_read_ms = 0;
  CHECK(!clock_reread_due(c));
  c.up_ms += kClockRereadMs - 1;
  c.since_read_ms = kClockRereadMs - 1;
  CHECK(!clock_reread_due(c));
  // A day with no time server: due.
  c.up_ms += 1;
  c.since_read_ms = kClockRereadMs;
  CHECK(clock_reread_due(c));
  // A time server answered at any point this boot: never.
  c.server_answered = true;
  CHECK(!clock_reread_due(c));
  c.server_answered = false;
  // No clock at all is the boot's own read (wait_for_clock_), not this.
  c.clock_set = false;
  CHECK(!clock_reread_due(c));
  c.clock_set = true;
  // The read failed (no Date header): again 10 minutes after the try, not
  // in a loop.
  c.tried = true;
  c.since_try_ms = 0;
  CHECK(!clock_reread_due(c));
  c.since_try_ms = kClockRereadRetryMs - 1;
  CHECK(!clock_reread_due(c));
  c.since_try_ms = kClockRereadRetryMs;
  c.since_read_ms = kClockRereadMs + kClockRereadRetryMs;
  CHECK(clock_reread_due(c));
  // It worked: the next one a day on.
  c.since_try_ms = 0;
  c.since_read_ms = 0;
  CHECK(!clock_reread_due(c));
  c.since_try_ms = kClockRereadMs;
  c.since_read_ms = kClockRereadMs - 1;
  CHECK(!clock_reread_due(c));
  // A restart kept the clock and nothing has read the header this boot:
  // 5 minutes in, once a time server has had its chance.
  ClockReread k;
  k.clock_set = true;
  k.up_ms = kClockKeptMs - 1;
  CHECK(!clock_reread_due(k));
  k.up_ms = kClockKeptMs;
  CHECK(clock_reread_due(k));
  k.server_answered = true;  // it answered in the first seconds, as it does on most networks
  CHECK(!clock_reread_due(k));
  // Dev's rule was "only while the clock is unset", so a set clock was
  // never read again: the boot above would have kept its first read for good.
}

// Stamps judged by millis() differences around its wrap, every 49.7 days.
static void test_wrap_stamps() {
  // A banner sent near the wrap for 300 s is up for its 300 s across it,
  // then over for good: 49.7 days later millis() comes round to the same
  // reading, where the plain sum (dev's say_up_) called it up again.
  bool on = true;
  const uint32_t at = 0xFFFFF000u;
  CHECK(say_up(on, at + 1000u, at, 300000));
  CHECK(say_up(on, at + 299999u, at, 300000));  // past the wrap
  CHECK(!say_up(on, at + 300000u, at, 300000));
  CHECK(!on);
  const uint32_t later = at + 60000u;  // the same 32 bits as at + 2^32 + 60 s
  CHECK(later - at < 300u * 1000u);     // what dev's sum saw
  CHECK(!say_up(on, later, at, 300000));
  // A new banner starts it again.
  on = true;
  CHECK(say_up(on, later, later, 10000));
  // "0 means never": the millisecond when millis() reads 0 is stored as 1.
  CHECK_EQ(ms_stamp(0), (uint32_t) 1);
  CHECK_EQ(ms_stamp(1), (uint32_t) 1);
  CHECK_EQ(ms_stamp(0xFFFFFFFFu), (uint32_t) 0xFFFFFFFFu);
  CHECK_EQ(ms_stamp(123456), (uint32_t) 123456);
  // The Top 25 card coming down at millis() == 0 waits its 10 minutes for
  // the next turn, where a stored 0 read as "never" and started the
  // first-turn minute (top25_tick_; golf_tick_ is the same).
  const uint32_t since = ms_stamp(0);
  CHECK(since != 0);
  CHECK(60000u - since < kTop25EveryMs);
  CHECK(kGolfEveryMs == kTop25EveryMs);
}

static void test_no_game_text() {
  // Favorites: ESPN said "no game" only once every favorite's read answered.
  // An off-season first favorite read before ESPN went away says nothing of
  // the three unread ones, so the board still says Waiting on ESPN.
  CHECK(!no_game_said(4, 1, true));
  CHECK_EQ(no_game_text(true, false, no_game_said(4, 1, true), 2), std::string("Waiting on ESPN"));
  CHECK(no_game_said(4, 4, false));
  CHECK_EQ(no_game_text(true, false, no_game_said(4, 4, false), 2), std::string(""));
  CHECK(no_game_said(0, 0, true));  // My team, and the Live fallback's card
  CHECK(!no_game_said(0, 0, false));
  // The miss count stops at 255 instead of wrapping to "ESPN answered".
  CHECK_EQ(miss_count_after(0), (uint8_t) 1);
  CHECK_EQ(miss_count_after(254), (uint8_t) 255);
  CHECK_EQ(miss_count_after(255), (uint8_t) 255);
  // No clock yet: nothing can have been read, whatever else is true
  CHECK_EQ(no_game_text(false, false, false, 0), std::string("Getting ready"));
  CHECK_EQ(no_game_text(false, true, true, 5), std::string("Getting ready"));
  // Clock set, first read still out
  CHECK_EQ(no_game_text(true, false, false, 0), std::string(""));
  // Reads failing, ESPN never answered for this team: after boot or a team change
  CHECK_EQ(no_game_text(true, false, false, 1), std::string("Waiting on ESPN"));
  CHECK_EQ(no_game_text(true, false, false, 7), std::string("Waiting on ESPN"));
  // ESPN said there is no game: stays so when later reads fail (the ticker adds the age)
  CHECK_EQ(no_game_text(true, false, true, 0), std::string(""));
  CHECK_EQ(no_game_text(true, false, true, 3), std::string(""));
  // Live modes keep their own "Looking for a live game" until a scan fails,
  // and "No live games right now" for a miss or two after one that worked
  CHECK_EQ(no_game_text(true, true, false, 0), std::string(""));
  CHECK_EQ(no_game_text(true, true, false, 1), std::string("Waiting on ESPN"));
  CHECK_EQ(no_game_text(true, true, true, 2), std::string(""));
  CHECK_EQ(no_game_text(true, true, true, 3), std::string("Waiting on ESPN"));
  // Nothing on the internet answered either
  CHECK_EQ(no_game_text(true, false, false, 2, false, 600000, Net::OFFLINE), std::string("Can't get online"));
  CHECK_EQ(no_game_text(true, true, false, 2, false, 600000, Net::OFFLINE), std::string("Can't get online"));
  CHECK_EQ(no_game_text(true, false, true, 2, false, 600000, Net::OFFLINE), std::string(""));
  // No clock on a network that only blocks the time servers, with ESPN out
  CHECK_EQ(no_game_text(false, false, false, 0, false, 30000, Net::ONLINE), std::string("Waiting on ESPN"));
  // A sign-in Wi-Fi says so in place of all of them, live modes too
  CHECK_EQ(no_game_text(false, false, false, 0, true), std::string("Wi-Fi needs a sign-in"));
  CHECK_EQ(no_game_text(true, false, false, 2, true), std::string("Wi-Fi needs a sign-in"));
  CHECK_EQ(no_game_text(true, true, false, 1, true), std::string("Wi-Fi needs a sign-in"));
  CHECK_EQ(no_game_text(true, false, false, 2, false), std::string("Waiting on ESPN"));
  // No clock: "Getting ready" for the first 30 s on Wi-Fi, then "Can't get online"
  // (no time server and no ESPN Date header answered), live modes too
  CHECK_EQ(kClockGraceMs, (uint32_t) 30000);
  CHECK_EQ(no_game_text(false, false, false, 0, false, 0), std::string("Getting ready"));  // off Wi-Fi
  CHECK_EQ(no_game_text(false, false, false, 0, false, 29999), std::string("Getting ready"));
  CHECK_EQ(no_game_text(false, false, false, 0, false, 30000), std::string("Can't get online"));
  CHECK_EQ(no_game_text(false, true, false, 0, false, 30000), std::string("Can't get online"));
  CHECK_EQ(no_game_text(false, false, true, 5, false, 600000), std::string("Can't get online"));
  // A sign-in page answered: that, before or after the 30 s
  CHECK_EQ(no_game_text(false, false, false, 0, true, 1000), std::string("Wi-Fi needs a sign-in"));
  CHECK_EQ(no_game_text(false, false, false, 0, true, 30000), std::string("Wi-Fi needs a sign-in"));
  // The clock is set: the time on Wi-Fi no longer matters
  CHECK_EQ(no_game_text(true, false, false, 0, false, 600000), std::string(""));
  CHECK_EQ(no_game_text(true, false, false, 1, false, 600000), std::string("Waiting on ESPN"));
  CHECK_EQ(kClockSetEpoch, parse_iso8601_z("2019-01-01T00:00:00Z"));
  CHECK(!clock_late(true, 600000));
  CHECK(!clock_late(false, 29999));
  CHECK(clock_late(false, 30000));
}

// The plain HTTP read of ESPN after joining Wi-Fi (captive.h). Only a clear
// portal answer is a sign-in network; anything ESPN could have sent is not.
static void test_captive() {
  // ESPN today: 200, JSON, "{}"
  CHECK(classify_probe(200, "", "application/json;charset=UTF-8", "{}") == Probe::OPEN);
  CHECK(classify_probe(200, "", "", "  \r\n[1]") == Probe::OPEN);
  CHECK(classify_probe(200, "", "application/json", "") == Probe::OPEN);
  CHECK(classify_probe(200, "", "", "\xEF\xBB\xBF{\"a\":1}") == Probe::OPEN);
  // ESPN's JSON error for a URL it no longer knows still means ESPN answered
  CHECK(classify_probe(404, "", "application/json", "{\"code\":404}") == Probe::OPEN);
  // Portals: a redirect to their sign-in page, over HTTP or HTTPS
  CHECK(classify_probe(302, "http://192.168.10.1:8002/index.php?zone=guest", "text/html", "") == Probe::CAPTIVE);
  CHECK(classify_probe(302, "https://login.hotelwifi.example/portal?mac=aa:bb", "", "") == Probe::CAPTIVE);
  CHECK(classify_probe(307, "HTTPS://Splash.Example.NET/", "", "") == Probe::CAPTIVE);
  CHECK(classify_probe(301, "http://user@portal.example/x", "", "") == Probe::CAPTIVE);
  // or their page in ESPN's place, or the status made for it
  CHECK(classify_probe(200, "", "text/html", "<!DOCTYPE html><html><head><title>Sign in") == Probe::CAPTIVE);
  CHECK(classify_probe(200, "", "", "\n  <html>") == Probe::CAPTIVE);
  CHECK(classify_probe(200, "", "text/html; charset=utf-8", "") == Probe::CAPTIVE);
  CHECK(classify_probe(511, "", "text/html", "<html>") == Probe::CAPTIVE);
  CHECK(classify_probe(511, "", "", "") == Probe::CAPTIVE);
  // ESPN sending plain HTTP on to HTTPS one day is still ESPN
  CHECK(classify_probe(301, "https://site.api.espn.com/apis/site/v2/sports/football/nfl/teams/6/record", "", "") ==
        Probe::OPEN);
  CHECK(classify_probe(302, "https://secure.espn.com:443/x", "", "") == Probe::OPEN);
  CHECK(classify_probe(302, "https://espn.com", "", "") == Probe::OPEN);
  // but a host that only ends in the same letters is not
  CHECK(classify_probe(302, "http://notespn.com/login", "", "") == Probe::CAPTIVE);
  CHECK(classify_probe(302, "http://espn.com.portal.example/login", "", "") == Probe::CAPTIVE);
  // Proves nothing: no answer, a relative or missing redirect, an error page
  // (ESPN's own Akamai "Access Denied" is HTML), an empty or odd body
  CHECK(classify_probe(0, "", "", "") == Probe::UNKNOWN);
  CHECK(classify_probe(-1, "", "", "") == Probe::UNKNOWN);
  CHECK(classify_probe(302, "/login", "", "") == Probe::UNKNOWN);
  CHECK(classify_probe(302, "", "", "") == Probe::UNKNOWN);
  CHECK(classify_probe(403, "", "text/html", "<HTML><HEAD>\n<TITLE>Access Denied</TITLE>") == Probe::UNKNOWN);
  CHECK(classify_probe(503, "", "text/html", "<html>") == Probe::UNKNOWN);
  CHECK(classify_probe(200, "", "", "") == Probe::UNKNOWN);
  CHECK(classify_probe(200, "", "text/plain", "OK") == Probe::UNKNOWN);
  CHECK(classify_probe(204, "", "", "") == Probe::UNKNOWN);

  // When to probe: once per join
  CHECK(probe_due(false, false, false, 0));
  CHECK(probe_due(false, true, true, 0));
  CHECK(!probe_due(true, false, false, 10 * 60 * 1000));
  // again every minute on a sign-in network
  CHECK(!probe_due(true, true, false, kProbeCaptiveRecheckMs - 1));
  CHECK(probe_due(true, true, false, kProbeCaptiveRecheckMs));
  // every two while reads fail on one that looked open
  CHECK(!probe_due(true, false, true, kProbeFailingRecheckMs - 1));
  CHECK(probe_due(true, false, true, kProbeFailingRecheckMs));
}

// Joined Wi-Fi that carries nothing (captive.h, DeadLink). The panel probes
// every 2 minutes while ESPN reads fail; the times below are worked out by
// hand on that 2-minute step.
static void test_dead_link() {
  const uint64_t MIN = 60 * 1000;
  // Probes every 2 minutes from `from` to `to` (both included), all silent
  // with reads failing; the minute of the first drop, or -1.
  auto first_drop = [&](DeadLink &d, uint64_t base, int from, int to, bool blocked = false, uint32_t ok = 0) {
    for (int m = from; m <= to; m += 2)
      if (d.probe(base + m * MIN, false, true, ok, blocked))
        return m;
    return -1;
  };
  {
    // The first silent probe at minute 0 starts the run; the one at 30 leaves.
    DeadLink d;
    CHECK_EQ(first_drop(d, 0, 0, 28), -1);
    CHECK(d.probe(30 * MIN, false, true, 0, false));
    // Still silent after the rejoin: a new run starts at 32, and at 62 it is
    // 30 minutes old, but the hold-off runs 4 hours from the drop at 30.
    CHECK_EQ(first_drop(d, 0, 32, 268), -1);
    CHECK(d.probe(270 * MIN, false, true, 0, false));
    // and the next one 4 hours after that
    CHECK_EQ(first_drop(d, 0, 272, 508), -1);
    CHECK(d.probe(510 * MIN, false, true, 0, false));
  }
  {
    // Never during an install, a switch or a setup: it waits, then leaves at
    // the first probe after.
    DeadLink d;
    CHECK_EQ(first_drop(d, 0, 0, 120, true), -1);
    CHECK(d.probe(122 * MIN, false, true, 0, false));
  }
  {
    // Anything that answers the probe, even an error page, starts it over:
    // a run from the next silent probe at 22 leaves at 52.
    DeadLink d;
    CHECK_EQ(first_drop(d, 0, 0, 18), -1);
    CHECK(!d.probe(20 * MIN, true, true, 0, false));
    CHECK_EQ(first_drop(d, 0, 22, 50), -1);
    CHECK(d.probe(52 * MIN, false, true, 0, false));
  }
  {
    // So does an ESPN read that got any answer between two probes, a refusal
    // too (the count is of answers, whatever the status).
    DeadLink d;
    CHECK_EQ(first_drop(d, 0, 0, 28, false, 7), -1);
    CHECK(!d.probe(30 * MIN, false, true, 8, false));
    CHECK_EQ(first_drop(d, 0, 32, 58, false, 8), -1);
    CHECK(d.probe(60 * MIN, false, true, 8, false));
  }
  {
    // Reads that stopped failing end the run.
    DeadLink d;
    CHECK_EQ(first_drop(d, 0, 0, 28), -1);
    CHECK(!d.probe(30 * MIN, false, false, 0, false));
    CHECK_EQ(first_drop(d, 0, 32, 60), -1);
    CHECK(d.probe(62 * MIN, false, true, 0, false));
  }
  {
    // Probes 5 minutes apart or less are one run; further apart, two.
    DeadLink d;
    CHECK(!d.probe(0, false, true, 0, false));
    CHECK(!d.probe(5 * MIN, false, true, 0, false));
    CHECK(!d.probe(10 * MIN, false, true, 0, false));
    CHECK(!d.probe(30 * MIN, false, true, 0, false));  // 20 minutes apart: a new run from 30
    CHECK(!d.probe(59 * MIN, false, true, 0, false));          // 29 minutes apart: a new run from 59
    CHECK_EQ(first_drop(d, 0, 61, 87), -1);
    CHECK(d.probe(89 * MIN, false, true, 0, false));
  }
  {
    // Wi-Fi going down ends the run, as a rejoin starts a new one.
    DeadLink d;
    CHECK_EQ(first_drop(d, 0, 0, 28), -1);
    d.link_down();
    CHECK(!d.probe(30 * MIN, false, true, 0, false));
    CHECK_EQ(first_drop(d, 0, 32, 58), -1);
    CHECK(d.probe(60 * MIN, false, true, 0, false));
  }
  {
    // A leave that failed asks again at the next silent probe, and the
    // hold-off runs from the leave that went through.
    DeadLink d;
    CHECK_EQ(first_drop(d, 0, 0, 28), -1);
    CHECK(d.probe(30 * MIN, false, true, 0, false));
    d.undo_drop();
    CHECK(d.probe(32 * MIN, false, true, 0, false));
    CHECK_EQ(first_drop(d, 0, 34, 270), -1);
    CHECK(d.probe(272 * MIN, false, true, 0, false));
  }
  {
    // Past the 32-bit millisecond wrap (49.7 days): a run across it still
    // counts 30 minutes, and a drop 2^32 ms ago doesn't hold off a new one.
    const uint64_t wrap = 1ULL << 32;
    DeadLink d;
    CHECK_EQ(first_drop(d, wrap - 10 * MIN, 0, 28), -1);
    CHECK(d.probe(wrap + 20 * MIN, false, true, 0, false));
    DeadLink e;
    CHECK_EQ(first_drop(e, 0, 0, 28), -1);
    CHECK(e.probe(30 * MIN, false, true, 0, false));
    // 32-bit times would read this run's end as 30 minutes after that drop
    CHECK_EQ(first_drop(e, wrap + 30 * MIN, 0, 28), -1);
    CHECK(e.probe(wrap + 60 * MIN, false, true, 0, false));
  }
}

static struct tm mk(int year, int yday, int wday, int hour, int min, int mon = 8, int mday = 5) {
  struct tm t{};
  t.tm_year = year - 1900;
  t.tm_yday = yday;
  t.tm_wday = wday;
  t.tm_hour = hour;
  t.tm_min = min;
  t.tm_mon = mon;
  t.tm_mday = mday;
  return t;
}

static void test_kickoff_label() {
  struct tm now = mk(2026, 247, 6, 10, 0);  // Sat Sep 5 10:00
  CHECK_EQ(kickoff_label(mk(2026, 247, 6, 14, 30), now), std::string("Today 2:30 PM"));
  CHECK_EQ(kickoff_label(mk(2026, 248, 0, 12, 0), now), std::string("Tomorrow 12:00 PM"));
  CHECK_EQ(kickoff_label(mk(2026, 251, 3, 19, 20), now), std::string("Wed 7:20 PM"));
  CHECK_EQ(kickoff_label(mk(2026, 256, 1, 0, 5, 8, 14), now), std::string("Sep 14 12:05 AM"));
  // ESPTime{}.to_c_tm(), what the panel gets for an epoch it can't convert:
  // no label rather than a read before the month table (found by fuzz_espn).
  CHECK_EQ(kickoff_label(mk(1900, -1, -1, 0, 0, -1, 0), now), std::string(""));
  // A year far enough out to overflow the day count in int.
  CHECK_EQ(kickoff_label(mk(2147481747, 0, 4, 19, 30, 0, 1), now), std::string("Jan 1 7:30 PM"));
  // Across New Year: a Jan 1 bowl game seen on Dec 31 is "Tomorrow", in a
  // year that isn't a leap year (2025, Dec 31 is day 364) and one that is
  // (2028, day 365). It read "Fri" while local_day counted 366 days a year.
  struct tm nye25 = mk(2025, 364, 3, 20, 0, 11, 31);  // Wed Dec 31 2025 8:00 PM
  CHECK_EQ(kickoff_label(mk(2026, 0, 4, 12, 0, 0, 1), nye25), std::string("Tomorrow 12:00 PM"));
  CHECK_EQ(kickoff_label(mk(2026, 1, 5, 19, 30, 0, 2), nye25), std::string("Fri 7:30 PM"));
  struct tm nye28 = mk(2028, 365, 0, 20, 0, 11, 31);  // Sun Dec 31 2028
  CHECK_EQ(kickoff_label(mk(2029, 0, 1, 12, 0, 0, 1), nye28), std::string("Tomorrow 12:00 PM"));
  // A week out across New Year: six days is a weekday, seven is the date.
  struct tm dec28 = mk(2025, 361, 0, 10, 0, 11, 28);  // Sun Dec 28 2025
  CHECK_EQ(kickoff_label(mk(2026, 2, 6, 15, 0, 0, 3), dec28), std::string("Sat 3:00 PM"));
  CHECK_EQ(kickoff_label(mk(2026, 3, 0, 15, 0, 0, 4), dec28), std::string("Jan 4 3:00 PM"));
  // Still one day apart on every other night of the year.
  CHECK_EQ(local_day(mk(2026, 59, 0, 0, 0, 2, 1)) - local_day(mk(2026, 58, 6, 0, 0, 1, 28)), (int64_t) 1);
}

// The label counts days in local time and the panel redraws it when
// local_day changes (gameday.cpp, day_tick_). A London panel still said
// "Tomorrow 1:30 PM" at midnight on 10/25, the night the clocks went back.
// Each zone: a kickoff, the first instant of its local day, and the label
// either side of that instant.
static void test_kickoff_midnight() {
  const char *was = getenv("TZ");
  std::string saved = was != nullptr ? was : "";
  struct Case {
    const char *tz, *kick, *midnight, *before, *after;
  } cases[] = {
      // London: the clocks go back at 2 AM BST, after that midnight.
      {"GMT0BST,M3.5.0/1,M10.5.0", "2026-10-25T13:30Z", "2026-10-24T23:00Z", "Tomorrow 1:30 PM", "Today 1:30 PM"},
      {"GMT0BST,M3.5.0/1,M10.5.0", "2026-10-26T19:00Z", "2026-10-26T00:00Z", "Tomorrow 7:00 PM", "Today 7:00 PM"},
      // US Central, falling back and springing forward.
      {"CST6CDT,M3.2.0,M11.1.0", "2026-11-01T18:00Z", "2026-11-01T05:00Z", "Tomorrow 12:00 PM", "Today 12:00 PM"},
      {"CST6CDT,M3.2.0,M11.1.0", "2027-03-14T17:00Z", "2027-03-14T06:00Z", "Tomorrow 12:00 PM", "Today 12:00 PM"},
      // Chile springs forward at midnight itself: Sunday starts at 1 AM.
      {"<-04>4<-03>,M9.1.6/24,M4.1.6/24", "2026-09-06T18:00Z", "2026-09-06T04:00Z", "Tomorrow 3:00 PM",
       "Today 3:00 PM"},
  };
  auto local = [](int64_t epoch) {
    time_t t = (time_t) epoch;
    struct tm out{};
    localtime_r(&t, &out);
    return out;
  };
  for (const auto &c : cases) {
    setenv("TZ", c.tz, 1);
    tzset();
    int64_t mid = parse_iso8601_z(c.midnight);
    struct tm kick = local(parse_iso8601_z(c.kick));
    struct tm before = local(mid - 1), after = local(mid);
    CHECK_EQ(kickoff_label(kick, before), std::string(c.before));
    CHECK_EQ(kickoff_label(kick, after), std::string(c.after));
    CHECK(after.tm_hour <= 1 && after.tm_min == 0);
    // The redraw comes at that instant, once: not in the evening before, and
    // not again when the clocks change later in the night.
    CHECK(local_day(before) != local_day(after));
    CHECK(local_day(local(mid - 6 * 3600)) == local_day(before));
    CHECK(local_day(local(mid + 6 * 3600)) == local_day(after));
  }
  if (saved.empty())
    unsetenv("TZ");
  else
    setenv("TZ", saved.c_str(), 1);
  tzset();
}

static void test_upcoming() {
  std::vector<Upcoming> up;
  CHECK(parse_upcoming_str(slurp("fixtures/schedule_nfl_dal.json"), 6, 3, up));
  CHECK_EQ(up.size(), (size_t) 3);
  if (up.size() == 3) {
    CHECK_EQ(up[0].event_id, std::string("401872930"));
    CHECK_EQ(up[0].opp_abbr, std::string("NYG"));
    CHECK_EQ(up[0].opp_id, (uint32_t) 19);
    CHECK(!up[0].home);
    CHECK_EQ(up[0].tv, std::string("NBC"));
    CHECK_EQ(up[0].kickoff_epoch, parse_iso8601_z("2026-09-14T00:20Z"));
    CHECK_EQ(up[1].opp_abbr, std::string("WSH"));
    CHECK(up[1].home);
    CHECK_EQ(up[2].opp_abbr, std::string("BAL"));
    CHECK(up[2].neutral);
  }
  // College: the first event is already final and must be skipped
  up.clear();
  CHECK(parse_upcoming_str(slurp("fixtures/schedule_ncaa_bc.json"), 103, 4, up));
  CHECK_EQ(up.size(), (size_t) 4);
  if (up.size() >= 3) {
    CHECK_EQ(up[0].event_id, std::string("401858214"));
    CHECK_EQ(up[0].opp_abbr, std::string("RUTG"));
    CHECK(up[0].home);
    CHECK_EQ(up[0].tv, std::string("ESPN2"));
    CHECK_EQ(up[2].tv, std::string(""));  // no broadcast listed yet
  }
  // A reply with no list of games is a failed read and leaves the list alone.
  // A season with nothing left to play has an empty list, and that clears it.
  for (const char *body : {"{}", R"({"code":500,"message":"internal error"})", R"({"events":null})",
                           R"({"events":{"message":"try again"}})"}) {
    CHECK(!parse_upcoming_str(body, 103, 4, up));
    CHECK_EQ(up.size(), (size_t) 4);
  }
  CHECK(parse_upcoming_str(slurp("fixtures/schedule_ncaa_bc_2026_post.json"), 103, 4, up));
  CHECK(up.empty());
  CHECK_EQ(schedule_url(League::NFL, 6), std::string("https://site.api.espn.com/apis/site/v2/sports/football/nfl/teams/6/schedule"));
}

static void test_live_games() {
  std::string json = slurp("fixtures/scoreboard_ncaa_live.json");
  LiveList games;
  CHECK(parse_live_games(json, games));
  CHECK(games.size() >= 1);
  bool found = false;
  for (const auto &g : games) {
    if (g.event_id == kLiveEvent) {
      found = true;
      CHECK_EQ(g.away_abbr, std::string("BOIS"));
      CHECK_EQ(g.home_abbr, std::string("ORE"));
      CHECK_EQ(g.away_id, kBoise);
      CHECK_EQ(g.home_id, kOregon);
      CHECK(g.group != 0);
    }
  }
  CHECK(found);
  LiveList none;
  std::string nfl = slurp("fixtures/scoreboard_nfl.json");
  CHECK(parse_live_games(nfl, none));
  CHECK_EQ(none.size(), (size_t) 0);
  // The earliest kickoff still to come, for the wait when nothing is live.
  int64_t next = -1;
  games.clear();
  CHECK(parse_live_games(json, games, &next));
  CHECK_EQ(next, parse_iso8601_z("2026-09-05T23:00Z"));
  none.clear();
  CHECK(parse_live_games(nfl, none, &next));
  CHECK_EQ(next, parse_iso8601_z("2026-09-10T00:20Z"));
  std::string finals = slurp("fixtures/scoreboard_ncaa_conf_titles.json");
  CHECK(parse_live_games(finals, none, &next));
  CHECK_EQ(next, (int64_t) 0);  // every game final: nothing left to wait for
  // A TBD kickoff sits at midnight Eastern with timeValid false and must not
  // count, or it would hold the wait at its floor all day.
  std::string tbd = R"({"events":[)"
                    R"({"id":"1","date":"2026-10-24T04:00Z","status":{"type":{"state":"pre"}},"competitions":[{"timeValid":false}]},)"
                    R"({"id":"2","date":"2026-10-24T19:30Z","status":{"type":{"state":"pre"}},"competitions":[{"timeValid":true}]},)"
                    R"({"id":"3","date":"2026-10-24T16:00Z","status":{"type":{"state":"post"}},"competitions":[{}]}]})";
  CHECK(parse_live_games(tbd, none, &next));
  CHECK_EQ(next, parse_iso8601_z("2026-10-24T19:30Z"));
  // ESPN's own day with no games has an empty list and is an answer. A reply
  // with no list is a failed read, tried again in a minute or so: taken as an
  // empty day, the next look at the games was three hours away.
  std::string off = slurp("fixtures/day_mlb_20261009.json");
  games.clear();
  CHECK(parse_live_games(off, games, &next));
  CHECK(games.empty() && next == 0);
  for (const char *body : {"{}", R"({"code":500,"message":"internal error"})", R"({"events":null})",
                           R"({"events":{"message":"try again"}})"}) {
    std::string doc = body;
    CHECK(!parse_live_games(doc, games, &next));
    Schedule day;
    CHECK_EQ(parse_team_game(doc, 6, std::string(), day), -1);
  }
  // A day is read one game at a time, so one that stops partway has given up
  // some of its games by then. The read fails and leaves everything it was
  // handed as it was. The recording's live games are near its end.
  for (size_t len : {json.size() / 2, json.size() - 3, json.size() - 1}) {
    std::string cut = json.substr(0, len);
    LiveList live(2);
    FinalList fin(1);
    PendingList pend(1);
    int64_t kick = 5, watched = 6, title = 7;
    const std::vector<uint32_t> watch{kBoise};
    CHECK(!parse_live_games(cut, live, &kick, &fin, &pend, &watch, &watched, 0, &title));
    CHECK_EQ(live.size(), (size_t) 2);
    CHECK_EQ(fin.size(), (size_t) 1);
    CHECK_EQ(pend.size(), (size_t) 1);
    CHECK(kick == 5 && watched == 6 && title == 7);
  }
  // An answer that isn't an object is a failed read, not a day with no games.
  for (const char *body : {"", "[]", "null", "503", "<html><body>Service Unavailable</body></html>"}) {
    std::string answer = body;
    int64_t kick = 5;
    CHECK(!parse_live_games(answer, none, &kick));
    CHECK_EQ(kick, (int64_t) 5);
  }
  CHECK(scan_url(League::NFL, parse_iso8601_z("2026-09-14T01:00Z")).find("dates=20260913") != std::string::npos);
  CHECK(scan_url(League::NCAA, 0).find("groups=80") != std::string::npos);
  // College basketball needs its group too, or the scan sees the Top 25 only.
  CHECK_EQ(scan_url(League::MCBB, parse_iso8601_z("2026-02-14T20:00Z")),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/mens-college-basketball/scoreboard"
                       "?groups=50&limit=300&dates=20260214"));
  CHECK(scan_url(League::NBA, 0).find("groups=") == std::string::npos);
  // A panel with no team picked reads college basketball's Top 25 slate.
  CHECK_EQ(scan_url(League::MCBB, parse_iso8601_z("2026-02-14T20:00Z"), true),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/mens-college-basketball/scoreboard"
                       "?dates=20260214"));
  CHECK(scan_url(League::NCAA, 0, true).find("groups=80") != std::string::npos);
  CHECK_EQ(scan_url(League::NHL, 0, true), scan_url(League::NHL, 0));
  // neutral splashes name both sides
  CHECK_EQ(decide_splash(live(0, 0), live(6, 0), true, true).text, std::string("DAL TOUCHDOWN"));
  CHECK_EQ(decide_splash(live(0, 0), live(0, 3), true, true).text, std::string("PHI FIELD GOAL"));
  CHECK_EQ(decide_splash(live(20, 21), live(20, 21, GameState::POST), true, true).text, std::string("PHI WINS!"));
}

static void test_clock_text() {
  GameSnapshot s = live(0, 0);
  s.display_clock = "0:42";
  s.period = 2;
  s.short_detail = "1:10 - 2nd";  // stale formatted text
  CHECK_EQ(clock_text(s), std::string("0:42 2nd"));
  s.period = 5;
  CHECK_EQ(clock_text(s), std::string("0:42 OT"));
  s.period = 6;
  CHECK_EQ(clock_text(s), std::string("0:42 2OT"));
  s.period = 2;
  s.display_clock = "0:00";
  s.short_detail = "Halftime";
  CHECK_EQ(clock_text(s), std::string("Halftime"));
  s.short_detail = "End of 3rd";
  CHECK_EQ(clock_text(s), std::string("End of 3rd"));
  s.display_clock = "";
  s.short_detail = "12:34 - 4th";
  CHECK_EQ(clock_text(s), std::string("12:34 4th"));

  // Between college overtimes ESPN says "End of 2nd OT", 13 characters; the
  // clock row holds 10 between the records on a wide board, 12 on a single
  // panel. The board names the period the way it does with a clock running.
  s.display_clock = "0:00";
  s.period = 6;
  s.short_detail = "End of 2nd OT";
  CHECK_EQ(clock_text(s), std::string("End 2OT"));
  s.period = 7;
  s.short_detail = "End of 3rd OT";
  CHECK_EQ(clock_text(s), std::string("End 3OT"));
  s.short_detail = "End of 3OT";
  CHECK_EQ(clock_text(s), std::string("End 3OT"));
  s.period = 9;
  s.short_detail = "End of 5th OT";
  CHECK_EQ(clock_text(s), std::string("End 5OT"));
  s.period = 5;
  s.short_detail = "End of OT";
  CHECK_EQ(clock_text(s), std::string("End of OT"));
  s.short_detail = "End of 1st OT";
  CHECK_EQ(clock_text(s), std::string("End OT"));
  s.short_detail = "End of 4th Quarter";  // not an overtime: left alone
  CHECK_EQ(clock_text(s), std::string("End of 4th Quarter"));
}

// The clock row's text from ESPN's between-period words, every league that
// has numbered overtimes: none is wider than the row's 10 characters.
static void test_clock_detail() {
  CHECK_EQ(clock_detail("End of 2nd OT"), std::string("End 2OT"));
  CHECK_EQ(clock_detail("End of 2OT"), std::string("End 2OT"));
  CHECK_EQ(clock_detail("End of 11th OT"), std::string("End 11OT"));
  CHECK_EQ(clock_detail("4.5 - 2nd"), std::string("4.5 2nd"));
  CHECK_EQ(clock_detail("End of 1st"), std::string("End of 1st"));
  CHECK_EQ(clock_detail("End of 2nd OTx"), std::string("End of 2nd OTx"));
  CHECK_EQ(clock_detail("End of 2"), std::string("End of 2"));
  CHECK_EQ(clock_detail("End of "), std::string("End of "));
  CHECK_EQ(clock_detail(""), std::string(""));
  for (const char *d : {"End of 2nd OT", "End of 3rd OT", "End of 4th OT", "End of 2OT", "End of 3OT", "End of OT",
                        "End of 1st", "End of 2nd", "End of 3rd", "End of 4th", "Halftime"})
    CHECK(clock_detail(d).size() <= 10);

  // Hockey: the NHL playoffs and college games number their overtimes.
  GameSnapshot h = live(2, 2);
  h.sport = Sport::HOCKEY;
  h.nhl.playoffs = true;
  h.period = 5;
  h.display_clock = "0:00";
  h.short_detail = "End of 2nd OT";
  CHECK_EQ(clock_text(h), std::string("End 2OT"));
  CHECK_EQ(ha_period_text(h), std::string("End of 2nd OT"));  // Home Assistant keeps ESPN's words
  // Late in that intermission ESPN has moved on to the 3rd overtime.
  h.period = 6;
  h.display_clock = "20:00";
  h.short_detail = "20:00 - 3OT";
  h.last_play = "End of 2nd Overtime";
  CHECK(hockey_late_intermission(h));
  CHECK_EQ(clock_text(h), std::string("End 2OT"));
  CHECK_EQ(ha_period_text(h), std::string("End of 2OT"));

  // Basketball names its breaks itself ("End 2OT"); ESPN's own words reach
  // the row only outside a known phase.
  GameSnapshot b = live(90, 90);
  b.sport = Sport::BASKETBALL;
  b.period = 6;
  b.nba.phase = Phase::OTHER;
  b.short_detail = "End of 2OT";
  CHECK_EQ(clock_text(b), std::string("End 2OT"));
}

static void test_color() {
  CHECK_EQ(parse_color("002a5c"), (uint32_t) 0x002a5c);
  CHECK_EQ(parse_color(""), (uint32_t) 0xFFFFFF);
  CHECK_EQ(parse_color("zzzzzz"), (uint32_t) 0xFFFFFF);
}

// ---- favorites mode: lock-on, release, collisions, playlist -------------------
static FavGame fav(GameState st, int64_t kick, int64_t final_at = 0) {
  FavGame g;
  g.valid = true;
  g.state = st;
  g.kickoff_epoch = kick;
  g.final_epoch = final_at;
  return g;
}

// The game last read live, once ESPN stops calling it live (last_live.h).
// The reads are counted a second at a time, as the panel's loop asks.
static void test_last_live() {
  const uint32_t minute = 60000, start = 0xFFFFFFFFu - 20 * minute;  // millis() starts over 20 minutes in
  Schedule s;
  s.valid = true;
  s.event_id = "401810001";
  GameSnapshot g;
  g.valid = true;
  g.event_id = s.event_id;
  g.state = GameState::POST;
  // The minutes after the last live read at which the game is looked at.
  auto looks = [&](bool completed, int hours) {
    LastLive l;
    l.live(s, 7, start);
    g.completed = completed;
    l.read(g);
    std::vector<int> at;
    for (uint32_t t = 0; t < (uint32_t) hours * 60 * minute; t += 1000)
      if (l.due(start + t)) {
        at.push_back(t / minute);
        l.look_ms = start + t;
      }
    CHECK(l.game.event_id.empty());  // forgotten, not back in 49 days
    return at;
  };
  CHECK(looks(true, 12) == (std::vector<int>{3, 6, 9, 12, 22, 32, 42, 52}));
  std::vector<int> off = looks(false, 12);  // suspended: on into the evening
  CHECK_EQ(off.size(), 50u);
  CHECK_EQ(off.back(), 472);

  LastLive l;
  CHECK_EQ(l.due_in(5000), UINT32_MAX);  // no game was live
  CHECK(!l.due(5000));
  l.live(s, 7, 5000);
  CHECK_EQ(l.due_in(5000), 3 * minute);
  CHECK_EQ(l.due_in(5000 + 2 * minute), minute);
  // Another game's answer says nothing about this one; its own next live
  // read starts over.
  g.event_id = "401810002";
  g.completed = false;
  l.read(g);
  CHECK(l.completed);
  g.event_id = s.event_id;
  l.read(g);
  CHECK(!l.completed);
  l.live(s, 7, 5000 + 100 * minute);
  CHECK(l.completed);
  CHECK_EQ(l.due_in(5000 + 100 * minute), 3 * minute);
}

// A favorite's team read: when it's due, and what a read whose answer was
// thrown away (the owner changed the list or the mode while it ran) leaves.
static void test_fav_read_due() {
  const uint32_t retry = 60000, refresh = 6 * 3600000u;
  CHECK(fav_read_due(true, 0, 5000, retry, refresh));         // never read
  CHECK(!fav_read_due(true, 5000, 5400, retry, refresh));     // a read started 0.4 s ago
  CHECK(fav_read_due(true, 5000, 65000, retry, refresh));     // failed: the retry a minute on
  CHECK(!fav_read_due(false, 5000, 65000, retry, refresh));   // has its game: the six-hour refresh
  CHECK(fav_read_due(false, 5000, 5000 + refresh, retry, refresh));
  // The team's page still names the game that ended. No minute-by-minute
  // reads, in football either (1,433 a day): a day's worth, from a 1:00 PM
  // kickoff's final at 4:00 PM.
  const uint32_t minute = 60000;
  CHECK_EQ(fav_same_final_ms(true, 2, 3 * 3600, refresh), refresh);          // looked ahead: nothing for days
  CHECK_EQ(fav_same_final_ms(true, 0, 3 * 3600, refresh), 15 * minute);     // the next game can come any time
  CHECK_EQ(fav_same_final_ms(true, 0, 12 * 3600 - 1, refresh), 15 * minute);
  CHECK_EQ(fav_same_final_ms(true, 0, 12 * 3600, refresh), 60 * minute);
  CHECK_EQ(fav_same_final_ms(true, 0, 60 * 86400, refresh), 60 * minute);   // the season is over
  CHECK_EQ(fav_same_final_ms(true, -1, 60 * 86400, refresh), 15 * minute);  // the look ahead failed: soon again
  // Hockey and volleyball can play the next day: 15 minutes all along.
  CHECK_EQ(fav_same_final_ms(false, 0, 17 * 3600, refresh), 15 * minute);
  int reads = 0;
  for (int64_t t = 3 * 3600; t < 27 * 3600; t += fav_same_final_ms(true, 0, t, refresh) / 1000)
    reads++;
  CHECK_EQ(reads, 9 * 4 + 15);
  // Add a team, remove another 0.4 s later: the new team's read is thrown
  // away. It's due again at once, not a minute later.
  uint32_t stamp = fav_stamp_after_drop(5000, true);
  CHECK_EQ(stamp, 0u);
  CHECK(fav_read_due(true, stamp, 5400, retry, refresh));
  // A dropped read that didn't stamp this field (a cup's, a side poll) keeps it.
  CHECK_EQ(fav_stamp_after_drop(5000, false), 5000u);
  // millis() wrapping past zero between the stamp and now.
  CHECK(fav_read_due(true, 0xFFFFF000u, 60000, retry, refresh));

  // A refresh that failed, begun 10 s before `now`: a favorite with its game
  // is read again 15 minutes after it failed, not six hours after.
  const uint32_t again = 15 * 60000u;
  for (uint32_t now : {30 * 60000u, 3 * refresh, 5000u}) {  // up less than six hours, longer, just past the wrap
    stamp = fav_stamp_after_fail(now - 10000, false, now, again, refresh);
    CHECK(!fav_read_due(false, stamp, now, retry, refresh));
    CHECK(!fav_read_due(false, stamp, now + again - 1, retry, refresh));
    CHECK(fav_read_due(false, stamp, now + again, retry, refresh));
    // One with no game yet keeps its minute.
    stamp = fav_stamp_after_fail(now - 10000, true, now, again, refresh);
    CHECK(!fav_read_due(true, stamp, now + 49999, retry, refresh));
    CHECK(fav_read_due(true, stamp, now + 50000, retry, refresh));
  }
}

// Favorites with their games, and every team read fails: the reads that start
// in the last of `hours`. In an outage (board: the board's reads fail too) the
// back-off holds them all, one read a wait however many teams are due. While
// the board's game still answers, nothing backs off and each team has its own
// 15 minutes.
static int fav_failed_reads(int teams, bool board, bool refused, uint32_t hours) {
  const uint32_t retry = 60000, refresh = 6 * 3600000u, again = 15 * 60000u;
  std::vector<uint32_t> stamp(teams, 1);
  Backoff run;
  uint32_t since = 0, wait = 0;
  int reads = 0;
  const uint32_t start = refresh + 1, end = start + hours * 3600000u;
  for (uint32_t now = start; now < end; now += 1000) {
    if (backoff_left_ms(since, wait, now) > 0)
      continue;
    for (auto &s : stamp) {
      if (!fav_read_due(false, s, now, retry, refresh))
        continue;
      reads += now >= end - 3600000u;
      s = fav_stamp_after_fail(now, false, now, again, refresh);
      if (fav_poll_effect(false, false, refused, board).back_off) {
        since = now;
        wait = run.fail(refused, 0, 0);  // 0: the shortest wait it can draw
      }
      break;
    }
  }
  return reads;
}

static void test_fav_failed_reads() {
  CHECK_EQ(fav_failed_reads(1, true, false, 12), 4);     // one team: every 15 minutes
  CHECK_EQ(fav_failed_reads(16, true, false, 12), 12);   // sixteen: one every 5 minutes at the most
  CHECK_EQ(fav_failed_reads(16, true, true, 12), 2);     // refused: one every 30 minutes at the most
  CHECK_EQ(fav_failed_reads(16, false, false, 12), 64);  // the board's game answers: 4 for each team
}

// Back in Favorite teams with a game that was live when it was last read:
// what happened since is celebrated and sent only while it is news.
static void test_fav_old_news() {
  const uint32_t min = 60000, day = 24 * 60 * min;
  GameSnapshot last = live(7, 3), won = live(21, 3, GameState::POST);
  CHECK_EQ(decide_splash(last, won, true).text, std::string("DAL WINS!"));  // what the old read would set off
  CHECK(!fav_old_news(last, 5000, 5000 + 10000));         // the board's own poll
  CHECK(!fav_old_news(last, 5000, 5000 + 20 * min));      // won during a 20-minute outage
  CHECK(!fav_old_news(last, 5000, 5000 + 31 * min));      // the other game had its turn: Switch every at 30 minutes
  CHECK(!fav_old_news(last, 5000, 5000 + 60 * min));
  CHECK(fav_old_news(last, 5000, 5000 + 60 * min + 1));
  CHECK(fav_old_news(last, 5000, 5000 + 17 * 60 * min));  // Live games since last night
  CHECK(fav_old_news(last, 5000, 5000 + 16 * day));
  // millis() wrapping (49.7 days) between the two reads.
  CHECK(!fav_old_news(last, 0xFFFFFFFFu - 5000, 5000));
  CHECK(fav_old_news(last, 0xFFFFFFFFu - 5000, 61 * min));
  // A favorite added during a game has no read before this one.
  CHECK(!fav_old_news(GameSnapshot{}, 0, 3 * day));
  // Last read before the start, as a game with no time yet is for up to six
  // hours: its start goes out. A final already read has nothing left to tell.
  CHECK(!fav_old_news(live(0, 0, GameState::PRE), 5000, 5000 + 6 * 60 * min));
  CHECK(!fav_old_news(won, 5000, 5000 + day));

  // Home Assistant: that game's final from last night never fires, and the
  // other favorite's next score still does.
  GameSnapshot other = live(0, 0);
  other.event_id = "other";
  HaTracker t;
  CHECK(t.update(last, false).empty());
  CHECK(t.update(other, false).empty());
  t.forget(last.event_id);
  t.forget("never seen");
  CHECK(t.update(won, false).empty());
  other.team_score = 3;
  CHECK_EQ(sf(t.update(other, false)).size(), (size_t) 1);
  // Still on when the board is back: the next things that happen are news.
  HaTracker back;
  CHECK(back.update(last, false).empty());
  back.forget(last.event_id);
  CHECK(back.update(live(14, 3), false).empty());  // still on: the touchdown while away is old
  auto e = sf(back.update(won, false));
  CHECK_EQ(e.size(), (size_t) 2);  // the last touchdown and the final
  CHECK(e.back().kind == HaKind::FINAL);
}

// How often a favorite's game that hasn't started is looked at, so a start
// that is set, moved up or missing is seen.
static void test_fav_look_every() {
  const uint32_t quarter = 15 * 60000u, hour = 60 * 60000u;
  const GameState pre = GameState::PRE;
  // Saturday April 10, 2027: game two of a doubleheader, at midnight Eastern
  // for want of a time.
  const int64_t day = parse_iso8601_z("2027-04-10T04:00Z");
  CHECK_EQ(fav_look_every_ms(pre, day, true, day - 1), 0u);              // Friday, 11:59 PM Eastern
  CHECK_EQ(fav_look_every_ms(pre, day, true, day), quarter);
  CHECK_EQ(fav_look_every_ms(pre, day, true, day + 14 * 3600), quarter);   // 2 PM: under way, for all the panel knows
  CHECK_EQ(fav_look_every_ms(pre, day, true, day + 25 * 3600), quarter);   // 1 AM Sunday: 10 PM Saturday in Seattle
  CHECK_EQ(fav_look_every_ms(pre, day, true, day + 31 * 3600), 0u);      // not played, and no new day yet
  // With a time, every hour from the day before.
  const int64_t kick = parse_iso8601_z("2027-01-17T02:00Z");
  CHECK_EQ(fav_look_every_ms(pre, kick, false, kick - 25 * 3600), 0u);
  CHECK_EQ(fav_look_every_ms(pre, kick, false, kick - 9 * 3600), hour);
  CHECK_EQ(fav_look_every_ms(pre, kick, false, kick + 3600), hour);      // delayed
  // A game under way, a final or no game has its own reads.
  CHECK_EQ(fav_look_every_ms(GameState::IN, kick, false, kick + 60), 0u);
  CHECK_EQ(fav_look_every_ms(GameState::POST, kick, false, kick + 9000), 0u);
  CHECK_EQ(fav_look_every_ms(GameState::NOT_FOUND, 0, false, kick), 0u);
  CHECK_EQ(fav_look_every_ms(pre, 0, false, kick), 0u);
}

// A settings change and the reads around it (settings_change.h), one case
// per stall the replay bench found.
static void test_settings_change() {
  // Three quick adds, live team last: the season read for the first team
  // waits while the board's next read is due, for 30 s after the change.
  CHECK(board_first(10000, 9000, true));
  CHECK(!board_first(10000, 9000, false));  // between the board's reads: side reads go
  CHECK(!board_first(10000, 0, true));      // no change: as before
  CHECK(board_first(9000 + kBoardFirstMs - 1, 9000, true));
  CHECK(!board_first(9000 + kBoardFirstMs, 9000, true));  // a board that keeps reading lets them through
  CHECK(board_first(5000, 0xFFFFF000u, true));            // millis() wrapping past zero

  // Three quick adds, the first a final: its game leaders read waits while
  // the other two favorites are unread, and goes once they're read.
  CHECK(leaders_wait(10000, 9000, true));
  CHECK(!leaders_wait(10000, 9000, false));
  CHECK(!leaders_wait(10000, 0, true));  // no change: ahead of the next read, as before
  CHECK(!leaders_wait(9000 + kBoardFirstMs, 9000, true));

  // A change while a season read is in flight: it stops, whatever changed,
  // and doesn't count as a failure, so it is read again on the card's turn.
  CHECK(job_moot_after_change(JobKind::SEASON, true, false));
  CHECK(job_moot_after_change(JobKind::SEASON, false, false));
  CHECK(!season_read_failed(false, true));
  CHECK(season_read_failed(false, false));  // a real failure still waits
  CHECK(!season_read_failed(true, false));

  // A board read stops when the board was cleared, not for a take-over ask.
  CHECK(job_moot_after_change(JobKind::BOARD, true, false));
  CHECK(!job_moot_after_change(JobKind::BOARD, false, false));
  // Side reads are small and the same whatever the board shows: they finish.
  CHECK(!job_moot_after_change(JobKind::SIDE, true, false));

  // Three quick adds: the first team's read in flight when the second add
  // lands still counts, since the team is still a favorite.
  CHECK(!job_moot_after_change(JobKind::FAV_TEAM, true, true));
  CHECK(fav_answer_counts(true, false, true, true));
  // A removed team's read, or one on a panel that left Favorite teams: dropped.
  CHECK(job_moot_after_change(JobKind::FAV_TEAM, true, false));
  CHECK(!fav_answer_counts(true, true, true, false));
  CHECK(!fav_answer_counts(true, false, false, true));
  // Removed and added back during the read: it stopped once, so it's dropped.
  CHECK(!fav_answer_counts(true, true, true, true));
  CHECK(fav_answer_counts(false, false, true, true));  // nothing changed

  // Take-over turned on in Live games with nothing live: the job running
  // then (or the long wait) no longer decides when the scan runs.
  CHECK(take_scan_now_after_job(4, 5, true));
  CHECK(!take_scan_now_after_job(5, 5, true));  // no ask while it ran
  CHECK(!take_scan_now_after_job(4, 5, false));  // take-over off, or not in Live games

  // mode=5&sport=none while a sport row plays: Live games stays.
  const uint8_t fav = 4;
  CHECK(sport_stop_keeps_mode(5, fav));
  CHECK(!sport_stop_keeps_mode(fav, fav));  // mode=4&sport=none: Favorite teams, every favorite
  CHECK(!sport_stop_keeps_mode(-1, fav));   // sport=none alone: as before
}

static void test_favorites() {
  FavRules r;
  r.lockon_s = 15 * 60;
  r.release_s = 30;
  r.alternate = false;
  r.rotate_s = 5 * 60;
  r.dwell_s = 10;
  const int64_t T = 1000000;

  // lock window: only within lockon_s before kickoff, while IN, or release_s after the final
  CHECK(!fav_locked(fav(GameState::PRE, T + 16 * 60), T, r));
  CHECK(fav_locked(fav(GameState::PRE, T + 15 * 60), T, r));
  CHECK(fav_locked(fav(GameState::PRE, T - 60), T, r));  // ESPN lag: still PRE past kickoff
  CHECK(fav_locked(fav(GameState::IN, T - 3600), T, r));
  CHECK(fav_locked(fav(GameState::POST, T - 3 * 3600, T - 29), T, r));
  CHECK(!fav_locked(fav(GameState::POST, T - 3 * 3600, T - 30), T, r));
  CHECK(!fav_locked(fav(GameState::POST, T - 3 * 3600, 0), T, r));  // already final when fetched
  CHECK(!fav_locked(FavGame{}, T, r));

  // playlist: nothing locked, cycle valid entries in slot order every dwell_s
  std::vector<FavGame> idle = {fav(GameState::PRE, T + 86400), FavGame{}, fav(GameState::PRE, T + 2 * 86400),
                               fav(GameState::PRE, T + 3 * 86400)};
  FavChoice c = pick_favorite(idle, T, r, -1, 0, -1);
  CHECK_EQ(c.index, 0);
  CHECK(!c.locked);
  c = pick_favorite(idle, T + 9, r, 0, T, -1);
  CHECK_EQ(c.index, 0);  // dwell not over
  c = pick_favorite(idle, T + 10, r, 0, T, -1);
  CHECK_EQ(c.index, 2);  // skips the empty slot
  c = pick_favorite(idle, T + 30, r, 3, T + 20, -1);
  CHECK_EQ(c.index, 0);  // wraps
  // a current entry that became invalid moves on at once
  c = pick_favorite(idle, T + 1, r, 1, T, -1);
  CHECK_EQ(c.index, 2);
  // nothing valid at all
  std::vector<FavGame> none = {FavGame{}, FavGame{}, FavGame{}, FavGame{}};
  c = pick_favorite(none, T, r, -1, 0, -1);
  CHECK_EQ(c.index, -1);

  // one locked: hold it regardless of dwell
  std::vector<FavGame> one = {fav(GameState::PRE, T + 86400), fav(GameState::IN, T - 600), fav(GameState::PRE, T + 86400),
                              FavGame{}};
  c = pick_favorite(one, T + 100, r, 0, T, -1);
  CHECK_EQ(c.index, 1);
  CHECK(c.locked);
  c = pick_favorite(one, T + 5000, r, 1, T + 100, -1);
  CHECK_EQ(c.index, 1);

  // collision, stick: the higher slot wins even when the lower one is shown
  std::vector<FavGame> two = {fav(GameState::IN, T - 600), fav(GameState::IN, T - 600), fav(GameState::PRE, T + 86400),
                              FavGame{}};
  c = pick_favorite(two, T + 5000, r, 1, T, -1);
  CHECK_EQ(c.index, 0);
  CHECK(c.locked);
  // collision, alternate: hold for rotate_s, then the next locked one, wrapping
  r.alternate = true;
  c = pick_favorite(two, T + 299, r, 0, T, -1);
  CHECK_EQ(c.index, 0);
  c = pick_favorite(two, T + 300, r, 0, T, -1);
  CHECK_EQ(c.index, 1);
  c = pick_favorite(two, T + 600, r, 1, T + 300, -1);
  CHECK_EQ(c.index, 0);
  // alternate with the shown entry not locked jumps to a locked one at once
  c = pick_favorite(two, T + 1, r, 2, T, -1);
  CHECK_EQ(c.index, 0);
  // The next flip, for a ticker day read that must stop for it: due when
  // pick_favorite moves on, none without another locked game or with one
  // picked with the remote, or on Stick.
  CHECK_EQ(alternate_flip_in_ms(r, false, true, T, T + 299), 1000u);
  CHECK_EQ(alternate_flip_in_ms(r, false, true, T, T + 300), 0u);
  CHECK_EQ(alternate_flip_in_ms(r, false, true, T, T), 300000u);
  CHECK_EQ(alternate_flip_in_ms(r, false, false, T, T + 300), UINT32_MAX);  // one game locked: it stays
  CHECK_EQ(alternate_flip_in_ms(r, true, true, T, T + 300), UINT32_MAX);    // the remote's pick holds
  // The idle playlist's 10-second turn: its last two seconds, and up to three late
  CHECK_EQ(fav_dwell_ending(T, 10, T + 7), false);
  CHECK_EQ(fav_dwell_ending(T, 10, T + 8), true);
  CHECK_EQ(fav_dwell_ending(T, 10, T + 12), true);
  CHECK_EQ(fav_dwell_ending(T, 10, T + 13), false);
  r.alternate = false;
  CHECK_EQ(alternate_flip_in_ms(r, false, true, T, T + 300), UINT32_MAX);   // Stick: no flip
  r.alternate = true;
  // Switch every 5 s: a minute of one-second looks alternates twelve times,
  // each game up for 5 seconds.
  r.rotate_s = 5;
  CHECK_EQ(alternate_flip_in_ms(r, false, true, T, T + 1), 4000u);
  CHECK_EQ(alternate_flip_in_ms(r, false, true, T, T + 5), 0u);
  {
    int at = 0, turns = 0;
    int64_t since = T;
    for (int64_t t = T + 1; t <= T + 60; t++) {
      c = pick_favorite(two, t, r, at, since, -1);
      if (c.index == at)
        continue;
      CHECK_EQ((int) (t - since), 5);
      CHECK_EQ(c.index, 1 - at);
      at = c.index;
      since = t;
      turns++;
    }
    CHECK_EQ(turns, 12);
  }
  r.rotate_s = 5 * 60;
  r.alternate = false;

  // pin: a pinned locked entry beats priority; a pinned idle entry only seeds the playlist
  c = pick_favorite(two, T + 5000, r, 0, T, 1);
  CHECK_EQ(c.index, 1);
  CHECK(c.locked);
  c = pick_favorite(idle, T + 5, r, 2, T, 2);
  CHECK_EQ(c.index, 2);
  CHECK(!c.locked);
  c = pick_favorite(idle, T + 10, r, 2, T, 2);
  CHECK_EQ(c.index, 3);  // dwell over, playlist continues past the pin
  // a pin on an empty slot is ignored
  c = pick_favorite(two, T + 5000, r, 0, T, 3);
  CHECK_EQ(c.index, 0);

  // a playlist: only its own teams cycle while idle, and the rules relax
  // inside it, never out to the other favorites
  std::vector<FavGame> list = idle;
  list[0].in_list = false;
  list[3].in_list = false;
  c = pick_favorite(list, T, r, -1, 0, -1);
  CHECK_EQ(c.index, 2);
  c = pick_favorite(list, T + 10, r, 2, T, -1);
  CHECK_EQ(c.index, 2);  // the only one in the playlist comes round again
  r.today_only = true;
  r.day_start = T - 3600;
  r.day_end = T + 3600;
  c = pick_favorite(list, T, r, -1, 0, -1);
  CHECK_EQ(c.index, 2);  // today only would leave nothing, so it relaxes
  r.today_only = false;
  std::vector<FavGame> out = {fav(GameState::PRE, T + 86400), FavGame{}};
  out[0].in_list = false;
  c = pick_favorite(out, T, r, -1, 0, -1);
  CHECK_EQ(c.index, -1);  // no card in the playlist: none from outside it
  // a favorite outside the playlist still locks on near its kickoff
  std::vector<FavGame> takes = {fav(GameState::PRE, T + 86400), fav(GameState::IN, T - 600)};
  takes[1].in_list = false;
  c = pick_favorite(takes, T, r, 0, T, -1);
  CHECK_EQ(c.index, 1);
  CHECK(c.locked);

  // Stick, two 7 PM games: rain holds the higher favorite's up, and ESPN
  // keeps it before its start. A quarter of an hour in, the lower one's live
  // game takes the board, and keeps it through its final.
  const int64_t K = T;
  std::vector<FavGame> rain = {fav(GameState::PRE, K), fav(GameState::IN, K)};
  c = pick_favorite(rain, K + 15 * 60, r, 0, K, -1);
  CHECK_EQ(c.index, 0);
  c = pick_favorite(rain, K + 16 * 60, r, 0, K, -1);
  CHECK_EQ(c.index, 1);
  CHECK(c.locked);
  CHECK_EQ(pick_favorite(rain, K + 3600, r, 1, K, 0).index, 0);  // picked with the remote: it holds
  rain[1] = fav(GameState::POST, K, K + 7200);
  CHECK_EQ(pick_favorite(rain, K + 7229, r, 1, K, -1).index, 1);
  CHECK_EQ(pick_favorite(rain, K + 7230, r, 1, K, -1).index, 0);  // nothing else on: the countdown again
  // It starts: the higher favorite has the board again.
  rain = {fav(GameState::IN, K), fav(GameState::IN, K)};
  CHECK_EQ(pick_favorite(rain, K + 7300, r, 1, K, -1).index, 0);
  // Another countdown is no reason to leave it, nor is an idle card.
  rain = {fav(GameState::PRE, K), fav(GameState::PRE, K + 3600), fav(GameState::PRE, K + 86400)};
  CHECK_EQ(pick_favorite(rain, K + 3000, r, 0, K, -1).index, 0);
  // ESPN gives the delayed game a new start, 8:30: its countdown is due the
  // usual time before that one, as for any higher favorite.
  rain = {fav(GameState::PRE, K + 5400), fav(GameState::IN, K)};
  CHECK_EQ(pick_favorite(rain, K + 5400 - r.lockon_s - 1, r, 1, K, -1).index, 1);
  CHECK_EQ(pick_favorite(rain, K + 5400 - r.lockon_s, r, 1, K, -1).index, 0);
  // Two held up and a third under way.
  rain = {fav(GameState::PRE, K), fav(GameState::PRE, K), fav(GameState::IN, K)};
  CHECK_EQ(pick_favorite(rain, K + 1800, r, 0, K, -1).index, 2);
  // The lower favorite is the one they play: one game, on the higher one's
  // side, though its card is read a poll behind the other's.
  rain = {fav(GameState::PRE, K), fav(GameState::IN, K)};
  rain[0].event = rain[1].event = 401;
  CHECK_EQ(pick_favorite(rain, K + 1800, r, 0, K, -1).index, 0);
}

// Which favorites' games off the board get polls of their own. The gap for the
// ticker's other games waits for those polls (strip_quiet_ms_), so a game that
// gets none must not count, or there is never a gap: with the score banner and
// the jump off, two favorites on at once stopped the ticker's other games.
static void test_fav_side_polled() {
  const int64_t T = 1786060800;
  auto game = [&](GameState st, int64_t kick, const char *id = "401910082") {
    GameSnapshot g;
    g.valid = true;
    g.event_id = id;
    g.state = st;
    g.kickoff_epoch = kick;
    return g;
  };
  const GameSnapshot board = game(GameState::IN, T - 3600, "401910081");
  GameSnapshot live = game(GameState::IN, T - 3600);
  for (bool stick : {true, false}) {
    // The banner or the jump on: polled, on Stick and on Alternate.
    CHECK(fav_side_polled(live, board, true, stick, T));
    CHECK(fav_side_polled(game(GameState::PRE, T), board, true, stick, T));  // ESPN is a poll late with the start
    CHECK(!fav_side_polled(game(GameState::PRE, T + 1), board, true, stick, T));
    CHECK(!fav_side_polled(game(GameState::POST, T - 9000), board, true, stick, T));
    // The board's own game, from the other side.
    CHECK(!fav_side_polled(game(GameState::IN, T - 3600, "401910081"), board, true, stick, T));
    // Both off, two games on: never read off the board.
    CHECK(!fav_side_polled(live, board, false, stick, T));
    CHECK(!fav_side_polled(game(GameState::PRE, T), board, false, stick, T));
  }
  // Both off and a start held up: Stick reads the delayed game to see it
  // begin, 15 minutes past its time, and the others while its countdown is on
  // the board. Alternate gets to both by turns.
  const GameSnapshot late = game(GameState::PRE, T - 15 * 60 - 1);
  CHECK(fav_side_polled(late, board, false, true, T));
  CHECK(!fav_side_polled(late, board, false, false, T));
  CHECK(!fav_side_polled(game(GameState::PRE, T - 15 * 60), board, false, true, T));
  const GameSnapshot late_board = game(GameState::PRE, T - 15 * 60 - 1, "401910081");
  CHECK(fav_side_polled(live, late_board, false, true, T));
  CHECK(!fav_side_polled(live, late_board, false, false, T));
  CHECK(!fav_side_polled(game(GameState::POST, T - 9000), late_board, false, true, T));
  // No start time yet, and no game read.
  GameSnapshot tbd = game(GameState::PRE, T - 3600);
  tbd.time_tbd = true;
  CHECK(!fav_side_polled(tbd, board, true, true, T));
  live.valid = false;
  CHECK(!fav_side_polled(live, board, true, true, T));
}

// A favorite's game that ends while the other favorite's game has the board.
// The board is walked a second at a time, as start_fav_job_ does: each time a
// game takes it, a final that waited counts from then (fav_final_up_).
struct FinalWalk {
  std::vector<FavGame> games;
  FavRules rules;
  int at{0};
  int64_t since{0};
  int pinned{-1};
  // Seconds each game had the board from `from` to `to`, and the first of them.
  std::vector<int64_t> secs, first;
  void ends(int i, int64_t now) {
    games[i].state = GameState::POST;
    games[i].final_epoch = now;
    games[i].final_new = i != at;
    if (i == at)
      since = now;
  }
  void run(int64_t from, int64_t to) {
    secs.assign(games.size(), 0);
    first.assign(games.size(), 0);
    for (int64_t t = from; t < to; t++) {
      FavChoice c = pick_favorite(games, t, rules, at, since, pinned);
      if (c.index != at) {
        at = c.index;
        since = t;
        if (games[at].final_new) {
          games[at].final_new = false;
          games[at].final_epoch = t;
        }
      }
      if (first[at] == 0)
        first[at] = t;
      secs[at]++;
    }
  }
};

// Stick, with nothing reading the other favorites' games: a game that ended
// hours before it is read again gives the board to the one still going.
static void test_fav_final_late() {
  const int64_t T = 1786060800;
  FavRules r;
  r.alternate = false;
  for (int64_t release : {30, 120, 1800, 3600}) {
    r.release_s = release;
    // Last read at its start, found over 3 h 31 min later.
    std::vector<FavGame> games = {fav(GameState::POST, T - 12000), fav(GameState::POST, T - 14000),
                                  fav(GameState::IN, T - 3600)};
    games[0].final_epoch = T - release;  // the top favorite's, just released
    games[1].final_epoch = fav_final_epoch(T, T - 12660, false);
    CHECK_EQ(pick_favorite(games, T, r, 0, T - 10000, -1).index, 2);
    CHECK_EQ(pick_favorite(games, T, r, 1, T - 2, -1).index, 2);
    // Read 30 seconds before: it has just ended, and gets its whole time.
    games[1].final_epoch = fav_final_epoch(T, T - 30, false);
    CHECK_EQ(pick_favorite(games, T, r, 1, T - 2, -1).index, 1);
    CHECK_EQ(pick_favorite(games, T + release - 1, r, 1, T - 2, -1).index, 1);
    CHECK_EQ(pick_favorite(games, T + release, r, 1, T - 2, -1).index, 2);
  }
  CHECK_EQ(fav_final_epoch(T, T - 300, false), T);        // five minutes is still just over
  CHECK_EQ(fav_final_epoch(T, T - 301, false), T - 301);  // past them, from the last read
  CHECK_EQ(fav_final_epoch(T, T - 3600, true), T);        // on the board through an outage, or picked with the remote
  CHECK_EQ(fav_final_epoch(T, 0, false), T);              // never read: now, as before

  // With a start held up too, on Stick with both switches off: rain holds the
  // highest favorite's game, the second is on and the third ended three hours
  // ago, unread since. The second's final has its time, the third is read and
  // is over, and the countdown is back.
  r.release_s = 30;
  std::vector<FavGame> rain = {fav(GameState::PRE, T - 7200), fav(GameState::POST, T - 9000, T),
                               fav(GameState::IN, T - 20000)};
  CHECK_EQ(pick_favorite(rain, T + 29, r, 1, T - 7000, -1).index, 1);
  CHECK_EQ(pick_favorite(rain, T + 30, r, 1, T - 7000, -1).index, 2);
  rain[2].state = GameState::POST;
  rain[2].final_epoch = fav_final_epoch(T + 31, T - 10800, false);
  CHECK_EQ(pick_favorite(rain, T + 31, r, 2, T + 30, -1).index, 0);
  // While that countdown has the board the others are read every 30 s, so one
  // that ends then has the board for its whole time.
  rain[2].final_epoch = fav_final_epoch(T + 60, T + 30, false);
  CHECK_EQ(pick_favorite(rain, T + 60, r, 0, T + 31, -1).index, 2);
  CHECK_EQ(pick_favorite(rain, T + 89, r, 2, T + 60, -1).index, 2);
  CHECK_EQ(pick_favorite(rain, T + 90, r, 2, T + 60, -1).index, 0);
}

// Take turns, a final on the board and another favorite's game on: no card
// between games until the final's fifteen seconds are over and that game is up.
static void test_fav_final_then_game() {
  const int64_t T = 1786060800;
  FavRules r;
  r.alternate = true;
  r.release_s = 1800;
  const FavGame over = fav(GameState::POST, T - 9000, T);
  CHECK(fav_final_then_game(over, true, T, r) && fav_final_then_game(over, true, T + 14, r));
  CHECK(!fav_final_then_game(over, true, T + 15, r));
  CHECK(!fav_final_then_game(over, false, T, r));  // nothing else on: the cards come as before
  CHECK(!fav_final_then_game(fav(GameState::POST, T - 9000), true, T, r));  // it was over when first read
  r.alternate = false;  // Stay with the higher team: the final has After the final, cards and all
  CHECK(!fav_final_then_game(over, true, T, r));
}

static void test_fav_final_off_board() {
  const int64_t T = 1786060800;
  auto start = [&](bool alternate) {
    FinalWalk w;
    w.games = {fav(GameState::IN, T - 9000), fav(GameState::IN, T - 8000)};
    w.rules.alternate = alternate;
    w.rules.rotate_s = 60;
    w.rules.release_s = 30;
    w.since = T;
    return w;
  };
  // Alternate: wherever in the other game's minute it ends, the final has the
  // board at once, for the whole of After the final, then the live game is back.
  for (int sec = 0; sec < 60; sec++) {
    FinalWalk w = start(true);
    w.ends(1, T + sec);
    w.run(T + sec, T + sec + 300);
    CHECK_EQ(w.first[1], T + sec);
    CHECK_EQ(w.secs[1], 30);
    CHECK_EQ(w.at, 0);
  }
  // A long After the final: they take turns, and the final is not on the
  // board after its time, counted from when it took it.
  {
    FinalWalk w = start(true);
    w.rules.release_s = 600;
    w.ends(1, T + 40);
    w.run(T + 40, T + 40 + 600);
    CHECK_EQ(w.first[1], T + 40);
    CHECK_EQ(w.secs[1], 300);
    w.run(T + 40 + 600, T + 40 + 900);
    CHECK_EQ(w.secs[1], 0);
  }
  // The board's own game ends in the last second of its turn: the final still
  // has its time.
  {
    FinalWalk w = start(true);
    w.ends(0, T + 59);
    w.run(T + 59, T + 59 + 300);
    CHECK_EQ(w.secs[0], 30);
    CHECK_EQ(w.at, 1);
  }
  // Switch every 5 seconds: its win screen (10 s) isn't cut off.
  {
    FinalWalk w = start(true);
    w.rules.rotate_s = 5;
    w.ends(1, T + 3);
    w.run(T + 3, T + 3 + 15);
    CHECK_EQ(w.secs[1], 15);
  }
  // Two finals together: one, then the other.
  {
    FinalWalk w = start(true);
    w.games.push_back(fav(GameState::IN, T - 7000));
    w.ends(1, T + 20);
    w.ends(2, T + 20);
    w.run(T + 20, T + 20 + 300);
    CHECK_EQ(w.first[1], T + 20);
    CHECK_EQ(w.first[2], T + 20 + 15);
    CHECK(w.secs[1] >= 15 && w.secs[2] >= 15);
    CHECK_EQ(w.at, 0);
  }
  // The board's own game ends at the end of its turn, the other a second
  // later: the first win still plays out, then the second has its turn.
  {
    FinalWalk w = start(true);
    w.ends(0, T + 58);
    w.run(T + 58, T + 59);
    w.ends(1, T + 59);
    w.run(T + 59, T + 59 + 60);
    CHECK_EQ(w.first[1], T + 58 + 15);
    CHECK(w.secs[1] >= 30);
  }
  // Stick with the higher team keeps the higher team's game, and drops the
  // other's final after five minutes: old news then.
  {
    FinalWalk w = start(false);
    w.ends(1, T + 10);
    w.run(T + 10, T + 10 + 299);
    CHECK_EQ(w.secs[1], 0);
    CHECK(fav_locked(w.games[1], T + 10 + 299, w.rules));
    CHECK(!fav_locked(w.games[1], T + 10 + 300, w.rules));
    CHECK(fav_final_over(w.games[1].final_epoch, true, T + 10 + 300, 30));
  }
  // A long After the final counts from the end of the game: once the wait is
  // over, a live game gets the board when that time is up, not later.
  {
    FinalWalk w = start(false);
    w.rules.release_s = 1800;
    w.games.push_back(fav(GameState::IN, T - 7000));
    w.ends(1, T);
    w.run(T, T + 300);
    CHECK_EQ(w.at, 0);
    w.games[1].final_new = false;  // the component's, at kFinalWaitS
    w.ends(0, T + 300);
    w.run(T + 300, T + 3600);
    CHECK_EQ(w.first[2], T + 300 + 1800);
  }
  // The higher team's game ends within those five minutes: both finals get
  // their time.
  {
    FinalWalk w = start(false);
    w.ends(1, T + 10);
    w.run(T + 10, T + 100);
    w.ends(0, T + 100);
    w.run(T + 100, T + 160);
    CHECK_EQ(w.secs[0], 30);
    CHECK_EQ(w.first[1], T + 130);
    CHECK_EQ(w.secs[1], 30);
  }
  // A game picked with the remote stays up.
  {
    FinalWalk w = start(true);
    w.pinned = 0;
    w.ends(1, T + 10);
    w.run(T + 10, T + 200);
    CHECK_EQ(w.secs[1], 0);
  }
  // Only a final that waits, or that just came up, holds off Jump to the action.
  FavGame g = fav(GameState::POST, T - 9000, T);
  CHECK(fav_final_first(g, T + 14));
  CHECK(!fav_final_first(g, T + 15));
  g.final_new = true;
  CHECK(fav_final_first(g, T + 60));
  CHECK(!fav_final_first(fav(GameState::POST, T - 9000), T));  // fetched already final
  CHECK(!fav_final_first(fav(GameState::IN, T - 9000), T));
}

// A schedule parsed from the team endpoint does not know its own league, so
// the caller has to stamp it. Without the stamp a college favorite polls the
// NFL scoreboard and never finds its game.
// The favorite Home Assistant follows while the idle playlist rotates.
static void test_followed_favorite() {
  const int64_t T = 1000000;
  CHECK_EQ(followed_favorite({}), -1);
  CHECK_EQ(followed_favorite({FavGame{}, FavGame{}}), -1);
  // Only the playlist being played: the sooner kickoff outside it doesn't count
  std::vector<FavGame> list = {fav(GameState::PRE, T + 86400), fav(GameState::PRE, T + 3 * 86400)};
  list[0].in_list = false;
  CHECK_EQ(followed_favorite(list), 1);
  // The next kickoff, whatever its slot
  CHECK_EQ(followed_favorite({fav(GameState::PRE, T + 3 * 86400), FavGame{}, fav(GameState::PRE, T + 86400),
                              fav(GameState::PRE, T + 2 * 86400)}),
           2);
  // A card that is already final loses to any upcoming game
  CHECK_EQ(followed_favorite({fav(GameState::POST, T - 3600), fav(GameState::PRE, T + 86400)}), 1);
  // No upcoming game: the first slot with a card
  CHECK_EQ(followed_favorite({FavGame{}, fav(GameState::POST, T - 3600), fav(GameState::POST, T - 60)}), 1);
}

static void test_schedule_league() {
  std::string json = slurp("fixtures/team_ncaa_bc.json");
  Schedule s;
  CHECK(parse_team_str(json, s));
  CHECK(s.valid);
  CHECK_EQ((int) s.league, 0);  // documents the gap: 0 is League::NFL

  adopt_league(s, League::NCAA);
  CHECK_EQ((int) s.league, (int) League::NCAA);

  std::string url = scoreboard_url((League) s.league, s.group, s.kickoff_epoch);
  CHECK(url.find("/college-football/") != std::string::npos);
  CHECK(url.find("/nfl/") == std::string::npos);
}

// Refresh Now, and the six hour schedule cycle. SCHEDULE_INTERVAL is 6 hours;
// the helper takes it as an argument so the test does not depend on the device
// constant.
static const uint32_t kSix = 6u * 60u * 60u * 1000u;

// Hawaii at home: a 7 PM tip in Honolulu is midnight Eastern in winter
// (05:00Z), which ESPN lists under the new day while a scan still reads the
// day before.
static void test_late_starts() {
  const int64_t tip = parse_iso8601_z("2027-01-17T05:00Z");
  CHECK(scan_url(League::MCBB, tip).find("dates=20270116") != std::string::npos);
  CHECK(late_start_day(League::MCBB, tip) != 0);
  CHECK(scan_url(League::MCBB, late_start_day(League::MCBB, tip)).find("dates=20270117") != std::string::npos);
  CHECK(team_day_url(League::MCBB, 50, late_start_day(League::MCBB, tip) - 4 * 3600).find("dates=20270117") !=
        std::string::npos);
  // From midnight Eastern in summer until the scan reads that day itself
  CHECK_EQ(late_start_day(League::MCBB, parse_iso8601_z("2027-01-17T03:59Z")), (int64_t) 0);
  for (const char *t : {"2027-01-17T04:00Z", "2027-01-17T08:59Z"})
    CHECK(scan_url(League::WCVB, late_start_day(League::WCVB, parse_iso8601_z(t))).find("dates=20270117") !=
          std::string::npos);
  CHECK_EQ(late_start_day(League::MCBB, parse_iso8601_z("2027-01-17T09:00Z")), (int64_t) 0);
  CHECK(scan_url(League::MCBB, parse_iso8601_z("2027-01-17T09:00Z")).find("dates=20270117") != std::string::npos);
  CHECK_EQ(late_start_day(League::MCBB, 5 * 3600), (int64_t) 0);  // no clock yet
  // The college leagues Hawaii has a team in, no others
  for (League l : {League::NCAA, League::MCBB, League::WCBB, League::WCVB, League::CBASE, League::CSOFT})
    CHECK(late_start_day(l, tip) != 0);
  for (League l : {League::NFL, League::MLB, League::NBA, League::NHL, League::MLS, League::EPL, League::MCHK})
    CHECK_EQ(late_start_day(l, tip), (int64_t) 0);

  // The next read: every look with a game on, at the next kickoff, or once the
  // hours are over
  const int64_t over = parse_iso8601_z("2027-01-17T09:00Z");
  CHECK_EQ(late_start_again(tip, true, 0), (int64_t) 0);
  CHECK_EQ(late_start_again(tip, false, 0), over);
  CHECK_EQ(late_start_again(tip, false, parse_iso8601_z("2027-01-17T17:00Z")), over);  // noon Eastern
  CHECK_EQ(late_start_again(tip - 1800, false, tip), tip);
  CHECK_EQ(late_start_again(tip + 60, false, tip), tip);  // due and not under way yet: the next look reads it

  // A look at 9 PM Central that found nothing on: the next is when they start
  const uint32_t three_hours = 3 * 60 * 60 * 1000;
  const int64_t nine_pm = parse_iso8601_z("2027-01-17T03:00Z");
  const uint32_t two_min = 2 * 60 * 1000;
  CHECK_EQ(wait_for_late_starts(League::MCBB, nine_pm, LateDay{}, two_min, three_hours), (uint32_t) 60 * 60 * 1000 + 1000);
  CHECK_EQ(wait_for_late_starts(League::MCBB, nine_pm, LateDay{}, two_min, two_min), two_min);
  CHECK_EQ(wait_for_late_starts(League::NBA, nine_pm, LateDay{}, two_min, three_hours), three_hours);
  // One that began before 04:00Z and ended after it didn't read the new day:
  // the next look is soon. Read with none to come, there is nothing to wait for.
  const int64_t just_in = parse_iso8601_z("2027-01-17T04:00Z") + 5;
  CHECK_EQ(wait_for_late_starts(League::MCBB, just_in, LateDay{}, two_min, three_hours), two_min);
  LateDay none;
  none.read(just_in, false, 0, 0);
  CHECK_EQ(wait_for_late_starts(League::MCBB, just_in, none, two_min, three_hours), three_hours);
  CHECK_EQ(wait_for_late_starts(League::MCBB, parse_iso8601_z("2027-01-17T09:00Z"), LateDay{}, two_min, three_hours),
           three_hours);
  CHECK_EQ(wait_for_late_starts(League::MCBB, 0, LateDay{}, two_min, three_hours), three_hours);  // no clock yet

  // A West Coast game is on at 04:02Z and the new day has the 05:00Z tip. It
  // ends, and the 04:50Z look, which doesn't read the new day, still knows
  // the tip: ten minutes to wait, not three hours.
  LateDay late;
  const int64_t first_look = parse_iso8601_z("2027-01-17T04:02Z"), second = parse_iso8601_z("2027-01-17T04:50Z");
  const int64_t noon = parse_iso8601_z("2027-01-17T17:00Z");
  CHECK(late.due(first_look, 7));
  late.read(first_look, false, tip, 0);
  CHECK(!late.due(second, 7));
  CHECK_EQ(late.next, tip);
  CHECK_EQ(wait_for_late_starts(League::MCBB, second, late, two_min, three_hours), (uint32_t) 10 * 60 * 1000);
  CHECK(late.due(tip, 7));
  CHECK_EQ(wait_for_late_starts(League::MCBB, tip + 30, late, two_min, three_hours), two_min);  // not under way yet
  late.read(tip + 120, true, noon, 0);
  CHECK(late.due(tip + 121, 7));  // on: read at every look
  // Only noon's game: nothing in these hours, so not read again in them
  late.read(second, false, noon, noon);
  CHECK_EQ(late.next, (int64_t) 0);
  CHECK_EQ(late.watched, (int64_t) 0);
  CHECK(!late.due(tip, 7));
  // A favorite's game outside the tournament the list is for counts too
  late.read(second, false, 0, tip);
  CHECK_EQ(late.watched, tip);
  CHECK(late.due(tip, 7));
  // From a playlist's teams to the whole league: the same teams, another read
  const std::vector<uint32_t> zags{2250};
  const uint32_t teams = late_day_key(0, false, true, zags), whole = late_day_key(0, false, false, zags);
  CHECK(late.due(second, teams));
  late.read(second, false, 0, 0);
  CHECK(!late.due(second + 60, teams));
  CHECK(late.due(second + 60, whole));
  CHECK(late_day_key(1, false, false, {}) != late_day_key(0, true, true, {}));
  // Read for something else, or before the clock was set right: due
  late.read(second, false, 0, 0);
  CHECK(late.due(second, 8));
  late.read(second + 30 * 86400, false, 0, 0);
  CHECK(late.due(second, 8));
}

// A look over at the time it began
static uint32_t rescan_ms(int64_t now, int64_t next, uint32_t lo, uint32_t hi) {
  return no_live_rescan_ms(now, next, lo, hi, now);
}

static void test_no_live_rescan() {
  const uint32_t lo = 2 * 60 * 1000, hi = 3 * 60 * 60 * 1000;
  int64_t now = parse_iso8601_z("2026-10-17T13:00Z");
  CHECK_EQ(rescan_ms(now, now + 45 * 60, lo, hi), (uint32_t) 45 * 60 * 1000);  // waits for kickoff
  CHECK_EQ(rescan_ms(now, now + 8 * 3600, lo, hi), hi);                        // capped
  CHECK_EQ(rescan_ms(now, now + 30, lo, hi), lo);                              // never under the floor
  CHECK_EQ(rescan_ms(now, now - 600, lo, hi), lo);  // due but not under way yet
  CHECK_EQ(rescan_ms(now, 0, lo, hi), hi);          // nothing left today
  CHECK_EQ(rescan_ms(0, now + 3600, lo, hi), lo);   // no clock yet

  // Saturday, 10 AM in London in summer, is when the day the scan reads
  // changes (09:00Z). A look at 9:15 has Friday's games, none to come: the
  // next is at 10, not 12:15, and that one has the 12:30 kickoff.
  const int64_t kick = parse_iso8601_z("2026-10-17T11:30Z");
  CHECK_EQ(rescan_ms(parse_iso8601_z("2026-10-17T08:15Z"), 0, lo, hi), (uint32_t) 45 * 60 * 1000 + 1000);
  CHECK_EQ(rescan_ms(parse_iso8601_z("2026-10-17T08:59Z"), 0, lo, hi), (uint32_t) 61 * 1000);
  CHECK_EQ(rescan_ms(parse_iso8601_z("2026-10-17T09:00Z"), kick, lo, hi), (uint32_t) 150 * 60 * 1000);
  CHECK_EQ(rescan_ms(parse_iso8601_z("2026-10-17T09:00Z"), 0, lo, hi), hi);  // nothing that day either
  // A look that began a second before the change read Friday, whatever the time now
  CHECK_EQ(no_live_rescan_ms(parse_iso8601_z("2026-10-17T09:00Z") + 1, 0, lo, hi,
                             parse_iso8601_z("2026-10-17T09:00Z") - 1),
           lo);
  // A kickoff before the change still comes first
  CHECK_EQ(rescan_ms(parse_iso8601_z("2026-10-17T08:15Z"), parse_iso8601_z("2026-10-17T08:30Z"), lo, hi),
           (uint32_t) 15 * 60 * 1000);
}

// A LeagueMask holds League value v as bit 1 << v. A league whose bit is 0,
// or shared with another league, drops out of the live scan, the finals
// rotation or a playlist's sports with no error.
static void test_league_bits() {
  LeagueMask seen = 0, list_seen = 0;
  size_t game_leagues = 0;
  for (const auto &l : kLeagues) {
    const uint8_t v = (uint8_t) l.league;
    const LeagueMask want = 1ull << v;
    CHECK(league_bit(v) == want && league_bit(l.league) == want);
    CHECK((seen & want) == 0);
    seen |= want;
    // A playlist's sports skip leaderboard leagues, which have no games to scan
    LeagueMask list = 0;
    CHECK(list_league_token(std::string("@lg:") + l.key, list));
    if (leaderboard_sport(l.sport)) {
      CHECK(list == 0);
      continue;
    }
    game_leagues++;
    CHECK(list != 0);
    CHECK(list == want);
    CHECK((list_seen & list) == 0);
    list_seen |= list;
  }
  CHECK_EQ((size_t) __builtin_popcountll(seen), kLeagueRowCount);
  CHECK_EQ((size_t) __builtin_popcountll(list_seen), game_leagues);
}

// The scan clock in the Live modes: when the wait for a live game is over,
// and what a failed scan does to it.
static void test_live_scan_clock() {
  const uint32_t min = 60 * 1000, three_h = 3 * 60 * min;
  // The wait.
  CHECK(live_rescan_due(5000, 0, three_h, false));                 // no wait running
  CHECK(!live_rescan_due(5000 + 20 * 1000, 5000, three_h, false));  // 20 s into 3 h
  CHECK(live_rescan_due(5000 + three_h, 5000, three_h, false));     // over, exactly
  CHECK(live_rescan_due(5000 + 20 * 1000, 5000, three_h, true));    // a favorite's kickoff
  CHECK(!live_rescan_due(100, 0xFFFFFF00u, three_h, false));        // across millis()' wrap
  CHECK(live_rescan_due(three_h, 0xFFFFFF00u, three_h, false));

  // After a failed scan. The saved team's card and the finals rotation start
  // over, so the retry scans; a followed game keeps its rotate clock.
  CHECK_EQ(live_clock_after_failed_scan(5000, true, false), (uint32_t) 0);
  CHECK_EQ(live_clock_after_failed_scan(5000, false, true), (uint32_t) 0);
  CHECK_EQ(live_clock_after_failed_scan(5000, false, false), (uint32_t) 5000);

  // The fallback's day: a scan at 1:00 finds nothing and waits 3 h for the
  // next kickoff. At 4:00 the scan fails (stamped at its start). The back-off
  // retry 20 s later must scan again, not wait until 7:00.
  uint32_t started = 4 * 60 * min;  // stamped when the 4:00 scan started
  started = live_clock_after_failed_scan(started, true, false);
  CHECK(live_rescan_due(4 * 60 * min + 20 * 1000, started, three_h, false));
  // Before the fix the stamp stayed, and the retry polled the card instead.
  CHECK(!live_rescan_due(4 * 60 * min + 20 * 1000, 4 * 60 * min, three_h, false));
}

static void test_schedule_due() {
  // Nothing fetched yet: the panel has to read the team endpoint.
  CHECK(schedule_due(false, false, 1000, 0, kSix));

  // Fresh schedule, nothing asked for: poll the game we already know about.
  CHECK(!schedule_due(true, false, kSix, kSix - 1000, kSix));

  // Older than the cycle: read it again.
  CHECK(schedule_due(true, false, 2 * kSix, kSix - 1000, kSix));
  CHECK(schedule_due(true, false, kSix, 0, kSix));  // exactly due

  // Refresh Now forces the re-read however fresh the schedule is, and whatever
  // the uptime. The second case is the v1.3.x bug: zeroing the timestamp on a
  // still valid schedule left the test as millis() >= 6 h, so Refresh Now did
  // nothing for the first six hours after a restart.
  CHECK(schedule_due(true, true, 1000, 500, kSix));
  CHECK(schedule_due(true, true, 60u * 1000u, 0, kSix));

  // Without the force flag that same state is not due: this is what made the
  // old refresh_now() a no-op, and it stays true so the force flag is the only
  // thing carrying Refresh Now.
  CHECK(!schedule_due(true, false, 60u * 1000u, 0, kSix));

  // millis() wraps every 49 days. Unsigned subtraction still gives the real
  // age, so a wrap must not force a spurious re-read.
  uint32_t before_wrap = 0xFFFFFFFFu - 1000u;
  CHECK(!schedule_due(true, false, 2000, before_wrap, kSix));  // ~3 s old
  CHECK(schedule_due(true, false, before_wrap + 1000u + kSix, before_wrap, kSix));
}

// Live games with nothing live and a first favorite whose season is over:
// the team read names no next game, and stays good for six hours.
static void test_team_step() {
  Schedule none;
  CHECK(parse_team_str(R"({"team":{"id":"8","color":"9d2235","nextEvent":[]}})", none));
  CHECK(none.valid);
  CHECK_EQ(none.event_id, "");
  const uint32_t read = 1000;
  // "Still no live games" comes back here 15 minutes after the team read:
  // no read of a game without an id.
  const uint32_t scan = read + 15u * 60u * 1000u;
  CHECK(team_step(none, schedule_due(none.valid, false, scan, read, kSix)) == TeamStep::WAIT);
  // Six hours on, or at Refresh Now, the team is read again.
  CHECK(team_step(none, schedule_due(none.valid, false, read + kSix, read, kSix)) == TeamStep::TEAM);
  CHECK(team_step(none, schedule_due(none.valid, true, scan, read, kSix)) == TeamStep::TEAM);
  // Never read: the team first.
  CHECK(team_step(Schedule{}, schedule_due(false, false, scan, 0, kSix)) == TeamStep::TEAM);
  // A team with a next game has that game polled.
  Schedule next = none;
  next.event_id = "401872999";
  CHECK(team_step(next, schedule_due(next.valid, false, scan, read, kSix)) == TeamStep::GAME);
}

// Live games keeps the game it followed across a restart (startup.h,
// LiveCache): the ids from recorded team documents, ages from the clock.
static void test_live_cache() {
  Schedule d;
  CHECK(parse_team_str(slurp("fixtures/team_ncaa_bc.json"), d));
  d.league = (uint8_t) League::NCAA;
  const int64_t followed = 1'800'000'000;
  LiveCache c = live_cache_save(d, 103, followed);
  Schedule s;
  uint32_t away = 0;
  // Restarted an hour into it: the same game and side, college's group kept.
  CHECK(live_cache_load(c, followed + 3600, s, away));
  CHECK(s.valid);
  CHECK_EQ(s.event_id, std::string("401856777"));
  CHECK_EQ(s.group, (uint32_t) 1);
  CHECK_EQ(s.league, (uint8_t) League::NCAA);
  CHECK_EQ(away, (uint32_t) 103);
  // Four hours is as long as a followed game can still be on.
  CHECK(live_cache_load(c, followed + LIVE_CACHE_MAX_AGE, s, away));
  CHECK(!live_cache_load(c, followed + LIVE_CACHE_MAX_AGE + 1, s, away));
  // A clock that jumped back, or no clock yet.
  CHECK(!live_cache_load(c, followed - 1, s, away));
  CHECK(!live_cache_load(c, 0, s, away));
  // Nothing live (a blank record), no clock at the save, an id too long for
  // the record or none at all: nothing comes back.
  CHECK(!live_cache_load(LiveCache{}, followed, s, away));
  CHECK(!live_cache_load(live_cache_save(d, 103, 0), followed, s, away));
  Schedule longid = d;
  longid.event_id = "1234567890123456";  // 16 characters, no room for the end
  CHECK(!live_cache_load(live_cache_save(longid, 103, followed), followed, s, away));
  Schedule none;
  none.valid = true;
  CHECK(!live_cache_load(live_cache_save(none, 103, followed), followed, s, away));
  // The longest id that fits: 15 characters.
  Schedule fits = d;
  fits.event_id = "123456789012345";
  CHECK(live_cache_load(live_cache_save(fits, 103, followed), followed, s, away));
  CHECK_EQ(s.event_id, std::string("123456789012345"));
}

static void test_team_cache() {
  Schedule d;
  CHECK(parse_team_str(slurp("fixtures/team_nfl_dal.json"), d));
  // Saved the evening before the game.
  int64_t saved = d.kickoff_epoch - 20 * 3600;
  TeamCache c;
  CHECK(team_cache_save(d, League::NFL, 6, saved, c));

  // Next morning, same team: straight to the scoreboard.
  Schedule s;
  CHECK(team_cache_load(c, League::NFL, 6, saved + 12 * 3600, s));
  CHECK(s.valid);
  CHECK_EQ(s.event_id, std::string("401872930"));
  CHECK_EQ(s.kickoff_epoch, d.kickoff_epoch);
  CHECK_EQ(s.group, d.group);
  CHECK_EQ(s.league, (uint8_t) League::NFL);

  // Another team, or the same id in the other league: read the team endpoint.
  CHECK(!team_cache_load(c, League::NFL, 21, saved + 60, s));
  CHECK(!team_cache_load(c, League::NCAA, 6, saved + 60, s));

  // More than a day old, or saved "in the future" (a clock that jumped back).
  CHECK(team_cache_load(c, League::NFL, 6, saved + TEAM_CACHE_MAX_AGE, s));
  CHECK(!team_cache_load(c, League::NFL, 6, saved + TEAM_CACHE_MAX_AGE + 1, s));
  CHECK(!team_cache_load(c, League::NFL, 6, saved - 1, s));

  // Kicked off more than four hours ago: that game is over.
  TeamCache late;
  CHECK(team_cache_save(d, League::NFL, 6, d.kickoff_epoch + 3600, late));
  CHECK(team_cache_load(late, League::NFL, 6, d.kickoff_epoch + TEAM_CACHE_GAME_OVER, s));
  CHECK(!team_cache_load(late, League::NFL, 6, d.kickoff_epoch + TEAM_CACHE_GAME_OVER + 1, s));

  // College keeps its conference group for the scoreboard request.
  Schedule bc;
  CHECK(parse_team_str(slurp("fixtures/team_ncaa_bc.json"), bc));
  TeamCache cc;
  CHECK(team_cache_save(bc, League::NCAA, 103, bc.kickoff_epoch - 3600, cc));
  Schedule sc;
  CHECK(team_cache_load(cc, League::NCAA, 103, bc.kickoff_epoch, sc));
  CHECK_EQ(sc.event_id, std::string("401856777"));
  CHECK_EQ(sc.group, (uint32_t) 1);
  CHECK_EQ(sc.league, (uint8_t) League::NCAA);

  // No next game, or an id too long for the record: the saved game goes, so
  // a game ESPN no longer lists can't come back at the next boot.
  Schedule none;
  none.valid = true;
  TeamCache n = c;
  CHECK(team_cache_save(none, League::NFL, 6, saved, n));
  CHECK(!team_cache_load(n, League::NFL, 6, saved + 60, s));
  Schedule longid = d;
  longid.event_id = "1234567890123456";  // 16 characters, no room for the end
  n = c;
  CHECK(team_cache_save(longid, League::NFL, 6, saved, n));
  CHECK(!team_cache_load(n, League::NFL, 6, saved + 60, s));
  // Nothing read, or no clock: the saved record stays as it is.
  CHECK(!team_cache_save(Schedule{}, League::NFL, 6, saved, n));
  CHECK(!team_cache_save(d, League::NFL, 6, 0, n));

  // A blank record (nothing saved yet reads back as zeros) is never used.
  TeamCache blank{};
  CHECK(!team_cache_load(blank, League::NFL, 0, 0, s));
}

static void test_boot_hold() {
  // Holding: no board yet, inside the cap.
  CHECK(boot_hold(false, 1000, 1000));
  CHECK(boot_hold(false, 1000, 1000 + BOOT_HOLD_CAP_MS - 1));
  // The cap ends it whether or not a board came.
  CHECK(!boot_hold(false, 1000, 1000 + BOOT_HOLD_CAP_MS));
  // The first scoreboard ends it at once.
  CHECK(!boot_hold(true, 1000, 1500));
  // No hold running.
  CHECK(!boot_hold(false, 0, 1500));
  // millis() wraps every 49 days: the age is still right.
  uint32_t before_wrap = 0xFFFFFFFFu - 2000u;
  CHECK(boot_hold(false, before_wrap, 3000));
  CHECK(!boot_hold(false, before_wrap, before_wrap + BOOT_HOLD_CAP_MS));
}

static void test_rotate_minutes() {
  // 1 minute is a real choice on the device page and in the app. Treating it
  // as corrupt at boot reset the mode to My team.
  CHECK(espn::rotate_minutes_valid(1));
  CHECK(espn::rotate_minutes_valid(30));
  CHECK(!espn::rotate_minutes_valid(0));
  CHECK(!espn::rotate_minutes_valid(31));
  CHECK(espn::rotate_minutes_valid(espn::kRotateDefaultMinutes));
  CHECK(espn::kRotateDefaultMinutes == 1);
  CHECK(espn::clamp_rotate_minutes(0) == 1);
  CHECK(espn::clamp_rotate_minutes(-5) == 1);
  CHECK(espn::clamp_rotate_minutes(1) == 1);
  CHECK(espn::clamp_rotate_minutes(45) == 30);

  // Under a minute: the five steps the apps' minus walks down to.
  for (int s : {5, 10, 15, 30, 45})
    CHECK(espn::rotate_seconds_valid(s));
  for (int s : {0, 1, 4, 6, 20, 59, 60, 255})
    CHECK(!espn::rotate_seconds_valid(s));
  // Saved seconds win over the minutes; 0 (none saved, or an older panel's
  // blank blob) and anything off the steps leave the minutes in charge.
  CHECK(espn::rotate_switch_s(1, 5) == 5);
  CHECK(espn::rotate_switch_s(1, 45) == 45);
  CHECK(espn::rotate_switch_s(1, 0) == 60);
  CHECK(espn::rotate_switch_s(7, 0) == 420);
  CHECK(espn::rotate_switch_s(30, 0) == 1800);
  CHECK(espn::rotate_switch_s(3, 7) == 180);
  CHECK(espn::rotate_switch_s(0, 0) == 60);  // a minutes byte out of range reads as the shortest
  // Saved seconds stand only beside the 1 minute they were saved with.
  CHECK(espn::rotate_saved_seconds(15, 1) == 15);
  CHECK(espn::rotate_saved_seconds(15, 5) == 0);  // older firmware set 5 minutes since
  CHECK(espn::rotate_switch_s(5, espn::rotate_saved_seconds(15, 5)) == 300);
  CHECK(espn::rotate_saved_seconds(7, 1) == 0);   // not a step
  CHECK(espn::rotate_saved_seconds(0, 1) == 0);
  // A request onto the nearest step, worked out by hand.
  CHECK(espn::snap_rotate_seconds(-5) == 5);
  CHECK(espn::snap_rotate_seconds(0) == 5);
  CHECK(espn::snap_rotate_seconds(7) == 5);
  CHECK(espn::snap_rotate_seconds(8) == 10);
  CHECK(espn::snap_rotate_seconds(12) == 10);
  CHECK(espn::snap_rotate_seconds(13) == 15);
  CHECK(espn::snap_rotate_seconds(22) == 15);
  CHECK(espn::snap_rotate_seconds(23) == 30);
  CHECK(espn::snap_rotate_seconds(45) == 45);
  CHECK(espn::snap_rotate_seconds(52) == 45);
  CHECK(espn::snap_rotate_seconds(53) == 60);
  CHECK(espn::snap_rotate_seconds(60) == 60);
  CHECK(espn::snap_rotate_seconds(89) == 60);
  CHECK(espn::snap_rotate_seconds(90) == 120);
  CHECK(espn::snap_rotate_seconds(1800) == 1800);
  CHECK(espn::snap_rotate_seconds(999999) == 1800);
}

// The root "id" of a recorded single-event document, so the event id check
// runs on every sport's document, not only football's.
static std::string root_id(const std::string &json) {
  size_t at = json.find("\"id\":\"");
  if (at == std::string::npos)
    return "";
  at += 6;
  return json.substr(at, json.find('"', at) - at);
}

// MLB single-event documents recorded 2026-10-07 (see fixtures/README.md).
static const uint32_t kBraves = 15, kDodgers = 19, kWhiteSox = 4, kBrewers = 8;

static GameSnapshot mlb_event(const char *file, uint32_t team) {
  GameSnapshot s;
  std::string json = slurp(file);
  CHECK(parse_event_str(json, Sport::BASEBALL, team, s, root_id(json)));
  return s;
}

static void test_mlb_urls() {
  CHECK_EQ(team_url(League::MLB, 15), std::string("https://site.api.espn.com/apis/site/v2/sports/baseball/mlb/teams/15"));
  CHECK_EQ(event_url(League::MLB, "401908016"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/baseball/mlb/scoreboard/401908016"));
  CHECK_EQ(team_logo_url(League::MLB, 15, "ATL"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/mlb/500-dark/scoreboard/atl.png&w=64&h=64"));
  CHECK_EQ(std::string(league_key(League::MLB)), std::string("mlb"));
  CHECK(league_by_key("mlb") != nullptr);
  CHECK(league_by_key("cfl") == nullptr);
  // A West Coast game still on at 2:30 AM Eastern is listed under the day it
  // started; the next morning's scan moves on to the new day.
  CHECK(scan_url(League::MLB, parse_iso8601_z("2026-10-08T06:30Z")).find("dates=20261007") != std::string::npos);
  CHECK(scan_url(League::MLB, parse_iso8601_z("2026-10-08T13:00Z")).find("dates=20261008") != std::string::npos);
  CHECK_EQ(scan_url(League::MLB, parse_iso8601_z("2026-10-08T13:00Z")),
           std::string("https://site.api.espn.com/apis/site/v2/sports/baseball/mlb/scoreboard?dates=20261008"));
  CHECK(league_sport(League::MLB) == Sport::BASEBALL);
  CHECK(league_sport(League::NCAA) == Sport::FOOTBALL);
  bool found = false;
  for (size_t i = 0; i < kTeamCount; i++) {
    if (kTeams[i].league == League::MLB && kTeams[i].espn_id == kBraves) {
      CHECK_EQ(team_option(kTeams[i]), std::string("MLB: Atlanta Braves"));
      found = true;
    }
  }
  CHECK(found);
}

static void test_mlb_team() {
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_mlb_atl.json"), s));
  CHECK_EQ(s.event_id, std::string("401908016"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-10-07T22:00Z"));
  CHECK_EQ(s.team_color, std::string("0c2340"));
  CHECK_EQ(s.team_record, std::string("94-68"));
}

static void test_mlb_live() {
  // Top 7th, LAD batting, runner on second, 2-1 count, two out. ATL is home.
  GameSnapshot t = mlb_event("fixtures/event_mlb_top.json", kBraves);
  CHECK(t.valid);
  CHECK(t.sport == Sport::BASEBALL);
  CHECK(t.state == GameState::IN);
  CHECK(t.team_home);
  CHECK_EQ(t.team_abbr, std::string("ATL"));
  CHECK_EQ(t.opp_abbr, std::string("LAD"));
  CHECK_EQ(t.team_score, 1);
  CHECK_EQ(t.opp_score, 1);
  CHECK(t.mlb.half == Half::TOP);
  CHECK_EQ((int) t.mlb.balls, 2);
  CHECK_EQ((int) t.mlb.strikes, 1);
  CHECK_EQ((int) t.mlb.outs, 2);
  CHECK_EQ((int) t.mlb.bases, (int) Baseball::SECOND);
  CHECK_EQ(t.possession, 2);  // the visitors bat in the top half
  CHECK_EQ(t.mlb.batter, std::string("M. Muncy"));
  CHECK_EQ(t.mlb.pitcher, std::string("D. Fuentes"));
  CHECK_EQ(t.mlb.team_hits, 2);
  CHECK_EQ(t.mlb.opp_hits, 3);
  CHECK_EQ(t.mlb.team_errors, 2);
  CHECK_EQ(t.mlb.opp_errors, 0);
  CHECK_EQ(t.mlb.series, std::string("LAD lead series 2-1"));
  CHECK_EQ(t.mlb.play_type, std::string("Ball"));
  CHECK_EQ(t.last_play, std::string("Pitch 3 : Ball 2"));
  CHECK_EQ(t.team_logo, std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/mlb/500-dark/scoreboard/atl.png&w=64&h=64"));
  CHECK_EQ(clock_text(t), std::string("Top 7th"));
  CHECK_EQ(baseball_count(t), std::string("2-1"));
  TickerOptions o;
  o.clock = false;
  CHECK_EQ(status_text(t, o, ""), std::string("2-1, 2 outs | P D. Fuentes, AB M. Muncy | Pitch 3 : Ball 2"));
  TickerOptions quiet = o;
  quiet.baseball_count = quiet.last_play = false;
  CHECK_EQ(status_text(t, quiet, ""), std::string("Top 7th"));
  // Football's switch doesn't touch the count.
  TickerOptions no_football = o;
  no_football.down_distance = false;
  CHECK_EQ(status_text(t, no_football, ""), status_text(t, o, ""));

  // The same game from the Dodgers' side: they bat.
  GameSnapshot d = mlb_event("fixtures/event_mlb_top.json", kDodgers);
  CHECK(!d.team_home);
  CHECK_EQ(d.possession, 1);
  CHECK_EQ(d.mlb.team_hits, 3);

  // Bottom 6th: the Braves bat, one out.
  GameSnapshot b = mlb_event("fixtures/event_mlb_bottom.json", kBraves);
  CHECK(b.mlb.half == Half::BOTTOM);
  CHECK_EQ(b.possession, 1);
  CHECK_EQ((int) b.mlb.outs, 1);
  CHECK_EQ(status_text(b, o, ""), std::string("1-1, 1 out | P E. Henriquez, AB L. Thomas | Pitch 2 : Ball 1"));

  // End of an inning: ESPN keeps a stale count, the panel must not show it.
  GameSnapshot e = mlb_event("fixtures/event_mlb_end.json", kBraves);
  CHECK(e.mlb.half == Half::END);
  CHECK_EQ((int) e.mlb.balls, -1);
  CHECK_EQ((int) e.mlb.outs, -1);
  CHECK_EQ((int) e.mlb.bases, 0);
  CHECK_EQ(e.possession, 0);
  CHECK_EQ(baseball_count(e), std::string(""));
  CHECK_EQ(clock_text(e), std::string("End 5th"));
  CHECK_EQ(status_text(e, o, ""), std::string("ATL 1 H 2 E, LAD 2 H 0 E | LAD lead series 2-1"));
}

static void test_mlb_pre_post() {
  GameSnapshot p = mlb_event("fixtures/event_mlb_pre.json", kBrewers);
  CHECK(p.state == GameState::PRE);
  CHECK_EQ(p.mlb.team_probable, std::string("R. Gasser"));
  CHECK_EQ(p.mlb.opp_probable, std::string("W. Buehler"));
  CHECK_EQ((int) p.mlb.balls, -1);
  CHECK_EQ(p.possession, 0);
  CHECK_EQ(p.odds, std::string("SD -112"));
  CHECK_EQ(p.tv, std::string("FS1"));
  TickerOptions o;
  std::string pre = status_text(p, o, "Today 10:00 PM");
  // The round from the fixture's notes leads, as on the device page
  CHECK_EQ(p.game_name, std::string("NLDS - Game 4"));
  CHECK(pre.rfind("NLDS - Game 4 | Today 10:00 PM | MIL leads series 2-1 | MIL R. Gasser vs SD W. Buehler | SD -112 | ",
                  0) == 0);
  // Each side's home run leader, with the RBIs when he leads those too, then
  // the forecast at an open-air park
  CHECK_EQ(p.team_leader, std::string("Bauers 26 HR"));
  CHECK_EQ(p.opp_leader, std::string("Machado 30 HR 91 RBI"));
  CHECK(pre.find(" | FS1 | Bauers 26 HR | Machado 30 HR 91 RBI | 82F Mostly clear at Petco Park") !=
        std::string::npos);
  TickerOptions no_leaders;
  no_leaders.leaders = false;
  CHECK(status_text(p, no_leaders, "Today 10:00 PM").find(" | FS1 | 82F Mostly clear at Petco Park") !=
        std::string::npos);

  GameSnapshot f = mlb_event("fixtures/event_mlb_final.json", kWhiteSox);
  CHECK(f.state == GameState::POST);
  CHECK(!f.team_winner);
  CHECK_EQ(f.team_score, 3);
  CHECK_EQ(f.opp_score, 9);
  CHECK_EQ(status_text(f, o, ""), std::string("Final | CHW 6 H 0 E, CLE 11 H 0 E | CHW lead series 2-1"));
  f.short_detail = "Final/10";
  CHECK(status_text(f, o, "").rfind("Final/10 | ", 0) == 0);

  // A real rainout (CHC @ CLE, 2026-04-04): ESPN sends post with completed false.
  GameSnapshot ppd = mlb_event("fixtures/event_mlb_postponed.json", 5);
  CHECK(ppd.state == GameState::POST);
  CHECK(!ppd.completed);
  CHECK_EQ(status_text(ppd, o, ""), std::string("Postponed"));
  GameSnapshot ppd_was = ppd;
  ppd_was.state = GameState::IN;
  ppd.team_score = 2;
  CHECK_EQ(decide_splash(ppd_was, ppd, true, true).text, std::string(""));

  // Extra innings for real: MIL @ TB went 12 (2026-10-27). The only
  // extra-inning coverage before this fixture faked a "Final/10" detail
  // on the nine-inning final above.
  GameSnapshot x12 = mlb_event("fixtures/event_mlb_final_12.json", kBrewers);
  CHECK(x12.state == GameState::POST);
  CHECK(x12.completed);
  CHECK_EQ(x12.period, 12);
  CHECK_EQ(x12.short_detail, std::string("Final/12"));
  CHECK(!x12.team_winner);
  CHECK_EQ(x12.team_score, 3);
  CHECK_EQ(x12.opp_score, 4);
  CHECK_EQ(x12.opp_abbr, std::string("TB"));

  // The 2025 Speedway Classic (ATL @ CIN) was suspended by rain in the
  // first inning and finished the next day. ESPN's document for it now
  // reads Final, with wasSuspended set on the competition. The parser
  // doesn't read that flag, so this pins only that a suspended game ESPN
  // has since finished parses as an ordinary final; it can't test a game
  // while it sits suspended (see fixtures/README.md).
  GameSnapshot sus = mlb_event("fixtures/event_mlb_suspended_final.json", kBraves);
  CHECK(sus.state == GameState::POST);
  CHECK(sus.completed);
  CHECK_EQ(sus.short_detail, std::string("Final"));
  CHECK(sus.team_winner);
  CHECK_EQ(sus.team_score, 4);
  CHECK_EQ(sus.opp_score, 2);
  CHECK_EQ(sus.opp_abbr, std::string("CIN"));

  GameSnapshot x;
  CHECK(!parse_event_str(slurp("fixtures/event_mlb_top.json"), Sport::BASEBALL, kWhiteSox, x));  // not in it
  CHECK(!parse_event_str(slurp("fixtures/event_mlb_top.json"), Sport::BASEBALL, kBraves, x, "401908017"));  // some other event
  CHECK(!parse_event_str("{nope", Sport::BASEBALL, kBraves, x));
}

static void test_mlb_splash() {
  GameSnapshot prev = mlb_event("fixtures/event_mlb_top.json", kBraves);
  auto after = [&](int us, int them, const char *play) {
    GameSnapshot c = prev;
    c.team_score += us;
    c.opp_score += them;
    c.mlb.play_type = play;
    return c;
  };
  CHECK_EQ(decide_splash(prev, after(1, 0, "Play Result"), true).text, std::string("RUN!"));
  CHECK_EQ(decide_splash(prev, after(3, 0, "Play Result"), true).text, std::string("3 RUNS!"));
  CHECK_EQ(decide_splash(prev, after(4, 0, "Home Run"), true).text, std::string("HOME RUN!"));
  CHECK_EQ(decide_splash(prev, after(1, 0, "Play Result"), true).color, (uint32_t) 0x0c2340);
  CHECK_EQ(decide_splash(prev, after(0, 1, "Play Result"), true).text, std::string("LAD SCORES"));
  CHECK_EQ(decide_splash(prev, after(0, 2, "Play Result"), true).text, std::string("LAD 2 RUNS"));
  CHECK_EQ(decide_splash(prev, after(0, 1, "Home Run"), true).text, std::string("LAD HOME RUN"));
  CHECK_EQ(decide_splash(prev, after(0, 1, "Home Run"), false).text, std::string(""));
  GameSnapshot hr = after(0, 2, "Play Result");
  hr.last_play = "Muncy homered to right (402 feet), Freeman scored.";
  CHECK_EQ(decide_splash(prev, hr, true).text, std::string("LAD HOME RUN"));
  // Live modes: neither side is ours.
  CHECK_EQ(decide_splash(prev, after(1, 0, "Play Result"), true, true).text, std::string("ATL SCORES"));
  CHECK_EQ(decide_splash(prev, after(0, 0, "Ball"), true).text, std::string(""));
  GameSnapshot fin = after(2, 0, "Play Result");
  fin.state = GameState::POST;
  fin.completed = true;
  GameSnapshot was = fin;
  was.state = GameState::IN;
  CHECK_EQ(decide_splash(was, fin, true).text, std::string("ATL WINS!"));
}

// Favorites list: the today-only filter and the season horizon.
static void test_favorites_filters() {
  const int64_t day = 86400;
  const int64_t now = 1791000000;  // a Wednesday afternoon, say
  FavRules r;
  r.day_start = now - 15 * 3600;
  r.day_end = r.day_start + day;
  auto card = [](GameState st, int64_t kick, int64_t horizon) {
    FavGame g;
    g.valid = true;
    g.state = st;
    g.kickoff_epoch = kick;
    g.horizon_s = horizon;
    return g;
  };
  const int64_t h = 10 * day;
  FavGame tonight = card(GameState::PRE, now + 4 * 3600, h);
  FavGame saturday = card(GameState::PRE, now + 3 * day, h);
  FavGame spring = card(GameState::PRE, now + 150 * day, h);       // MLB in December
  FavGame bye_week = card(GameState::PRE, now + 13 * day, 0);      // football: no horizon
  FavGame old_final = card(GameState::POST, now - 40 * day, h);    // last season's final
  FavGame live = card(GameState::IN, now - 3600, h);
  FavGame final_today = card(GameState::POST, r.day_start + 3600, h);

  CHECK(fav_idle_ok(tonight, now, r, false));
  CHECK(fav_idle_ok(saturday, now, r, false));
  CHECK(!fav_idle_ok(spring, now, r, false));
  CHECK(fav_idle_ok(bye_week, now, r, false));
  CHECK(!fav_idle_ok(old_final, now, r, false));
  CHECK(fav_idle_ok(tonight, now, r, true));
  CHECK(!fav_idle_ok(saturday, now, r, true));
  CHECK(fav_idle_ok(live, now, r, true));
  CHECK(fav_idle_ok(final_today, now, r, true));
  CHECK(!fav_idle_ok(FavGame{}, now, r, false));

  // The playlist skips the out-of-season card.
  std::vector<FavGame> games = {saturday, spring, tonight};
  FavChoice c = pick_favorite(games, now, r, 0, now - 20, -1);
  CHECK_EQ(c.index, 2);
  c = pick_favorite(games, now, r, 2, now - 20, -1);
  CHECK_EQ(c.index, 0);
  // Today only: just tonight's game, and it stays up past the dwell.
  r.today_only = true;
  c = pick_favorite(games, now, r, 2, now - 20, -1);
  CHECK_EQ(c.index, 2);
  CHECK(!c.locked);
  // Nothing today: the filter relaxes to the season horizon...
  std::vector<FavGame> quiet = {saturday, spring};
  c = pick_favorite(quiet, now, r, -1, 0, -1);
  CHECK_EQ(c.index, 0);
  c = pick_favorite(quiet, now, r, 0, now - 20, -1);
  CHECK_EQ(c.index, 0);
  // ...and with every team out of season, any card beats a blank panel.
  std::vector<FavGame> winter = {spring, old_final};
  c = pick_favorite(winter, now, r, -1, 0, -1);
  CHECK_EQ(c.index, 0);
  c = pick_favorite(winter, now, r, 0, now - 20, -1);
  CHECK_EQ(c.index, 1);
  // A remote press shows its card for the dwell even when today-only would
  // skip it, then the playlist moves on.
  c = pick_favorite(games, now, r, 0, now, 0);
  CHECK_EQ(c.index, 0);
  c = pick_favorite(games, now, r, 0, now - 20, 0);
  CHECK_EQ(c.index, 2);
  // A locked game still wins over everything.
  r.today_only = false;
  std::vector<FavGame> mixed = {saturday, live};
  c = pick_favorite(mixed, now, r, 0, now, -1);
  CHECK_EQ(c.index, 1);
  CHECK(c.locked);
}

// Soccer single-event documents (see fixtures/README.md): Brazilian Serie A
// recorded live 2026-10-08, MLS and Premier League pre-game and finals, a
// Champions League final on penalties and a World Cup game after extra time.
static const uint32_t kArsenal = 359, kLeeds = 357, kSunderland = 366, kMiami = 20232, kDcUnited = 193,
                      kInter = 1936, kCorinthians = 874, kVasco = 3454, kMirassol = 9169, kBragantino = 6079,
                      kPsg = 160, kArgentina = 202, kCruzeiro = 2022;

static GameSnapshot soccer_event(const char *file, uint32_t team) {
  GameSnapshot s;
  std::string json = slurp(file);
  CHECK(parse_event_str(json, Sport::SOCCER, team, s, root_id(json)));
  return s;
}

static void test_soccer_urls() {
  CHECK_EQ(team_url(League::EPL, kArsenal), std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/eng.1/teams/359"));
  CHECK_EQ(team_url(League::MLS, kMiami), std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/usa.1/teams/20232"));
  CHECK_EQ(event_url(League::EPL, "401879268"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/eng.1/scoreboard/401879268"));
  // A soccer schedule lists past results unless asked for fixtures.
  CHECK_EQ(schedule_url(League::EPL, kArsenal),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/eng.1/teams/359/schedule?fixture=true"));
  CHECK_EQ(schedule_url(League::MLB, 15), std::string("https://site.api.espn.com/apis/site/v2/sports/baseball/mlb/teams/15/schedule"));
  CHECK_EQ(team_logo_url(League::EPL, kArsenal, "ARS"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/soccer/500-dark/359.png&w=64&h=64"));
  CHECK_EQ(team_logo_url(League::MLS, kMiami, "MIA"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/soccer/500-dark/20232.png&w=64&h=64"));
  CHECK_EQ(std::string(league_key(League::EPL)), std::string("epl"));
  CHECK_EQ(std::string(league_key(League::MLS)), std::string("mls"));
  CHECK(league_by_key("epl") != nullptr && league_by_key("epl")->season_list);
  CHECK(league_by_key("mls") != nullptr && league_by_key("mls")->logo_by_id);
  CHECK(league_sport(League::EPL) == Sport::SOCCER);
  CHECK(league_sport(League::MLS) == Sport::SOCCER);
  int epl = 0, mls = 0;
  for (size_t i = 0; i < kTeamCount; i++) {
    const Team &t = kTeams[i];
    epl += t.league == League::EPL;
    mls += t.league == League::MLS;
    // A golfer, driver or fighter somebody follows is no team: fav_ leaves them out
    CHECK(!leaderboard_league(t.league));
    if (t.league == League::EPL && t.espn_id == kArsenal)
      CHECK_EQ(team_option(t), std::string("EPL: Arsenal"));
    if (t.league == League::MLS && t.espn_id == kMiami)
      CHECK_EQ(team_option(t), std::string("MLS: Inter Miami CF"));
  }
  CHECK_EQ(epl, 20);
  CHECK_EQ(mls, 30);
}

static void test_soccer_team() {
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_epl_ars.json"), s));
  CHECK_EQ(s.event_id, std::string("401879268"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-10-10T11:30Z"));
  CHECK_EQ(s.team_color, std::string("e20520"));
  CHECK_EQ(s.team_record, std::string("4-0-1"));
  CHECK(parse_team_str(slurp("fixtures/team_mls_mia.json"), s));
  CHECK_EQ(s.event_id, std::string("761847"));
  CHECK_EQ(s.team_record, std::string("12-10-5"));

  // The fixture list feeds Up next the same way football's schedule does.
  std::vector<Upcoming> up;
  CHECK(parse_upcoming_str(slurp("fixtures/schedule_mls_mia.json"), kMiami, 4, up));
  CHECK_EQ(up.size(), (size_t) 2);
  CHECK_EQ(up[0].event_id, std::string("761847"));
  CHECK_EQ(up[0].opp_id, kDcUnited);
  CHECK_EQ(up[0].opp_abbr, std::string("DC"));
  CHECK(up[0].home);
  CHECK_EQ(up[0].tv, std::string("Apple TV"));
  CHECK_EQ(up[1].opp_abbr, std::string("NYC"));
  CHECK_EQ(up[1].kickoff_epoch, parse_iso8601_z("2026-10-14T23:30Z"));
}

static void test_soccer_pre() {
  GameSnapshot a = soccer_event("fixtures/event_epl_pre.json", kArsenal);
  CHECK(a.valid);
  CHECK(a.sport == Sport::SOCCER);
  CHECK(a.state == GameState::PRE);
  CHECK(a.team_home);
  CHECK_EQ(a.opp_abbr, std::string("LEE"));
  CHECK_EQ(a.team_record, std::string("4-0-1"));  // W-D-L, the order of ESPN's standings
  // ESPN sends the newest result first ("LWWWW": Arsenal lost their last
  // game); the ticker prints it oldest first like a league table.
  CHECK_EQ(a.soc.team_form, std::string("WWWWL"));
  CHECK_EQ(a.soc.opp_form, std::string("DDLWD"));
  CHECK_EQ(a.soc.team_line, std::string("-275"));
  CHECK_EQ(a.soc.draw_line, std::string("+425"));
  CHECK_EQ(a.soc.opp_line, std::string("+750"));
  CHECK(a.soc.goals.empty());
  CHECK_EQ(a.team_logo, std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/soccer/500-dark/359.png&w=64&h=64"));
  TickerOptions o;
  CHECK_EQ(status_text(a, o, "Sat 7:30 AM"),
           std::string("Sat 7:30 AM | Form ARS WWWWL, LEE DDLWD | ARS -275, draw +425, LEE +750 | O/U 2.5 | USA Net | "
                       "Emirates Stadium"));
  // From the visitors' side the line turns around.
  GameSnapshot l = soccer_event("fixtures/event_epl_pre.json", kLeeds);
  CHECK(!l.team_home);
  CHECK_EQ(l.soc.team_line, std::string("+750"));
  CHECK_EQ(l.soc.opp_line, std::string("-275"));

  GameSnapshot m = soccer_event("fixtures/event_mls_pre.json", kMiami);
  CHECK_EQ(m.team_record, std::string("12-10-5"));
  CHECK_EQ(status_text(m, o, "Sat 7:30 PM"),
           std::string("Sat 7:30 PM | Form MIA DDWDL, DC DWDLD | MIA -270, draw +425, DC +500 | O/U 3.5 | Apple TV | "
                       "Nu Stadium"));
  TickerOptions no_odds = o;
  no_odds.odds = false;
  CHECK_EQ(status_text(m, no_odds, ""),
           std::string("Scheduled | Form MIA DDWDL, DC DWDLD | Nu Stadium"));
  // Only the favorite's line without the three-way one.
  GameSnapshot partial = m;
  partial.soc.opp_line.clear();
  CHECK_EQ(status_text(partial, o, "Sat 7:30 PM").find("MIA -270, draw +425 | O/U 3.5") != std::string::npos, true);

  GameSnapshot none;
  none.sport = Sport::SOCCER;
  CHECK_EQ(status_text(none, o, ""), std::string("No upcoming game"));
}

static void test_soccer_live() {
  TickerOptions o;
  o.clock = false;  // as the component asks: the clock has its own row

  // First half, no goals yet: an empty situation row.
  GameSnapshot fh = soccer_event("fixtures/event_soccer_first_half.json", kCruzeiro);
  CHECK(fh.state == GameState::IN);
  CHECK_EQ(fh.soc.status, std::string("STATUS_FIRST_HALF"));
  CHECK_EQ(clock_text(fh), std::string("25'"));
  CHECK_EQ(soccer_situation(fh), std::string(""));
  CHECK_EQ(status_text(fh, o, ""),
           std::string("Cards CRU 1Y, SAO 1Y | Possession CRU 64.1%, SAO 35.9% | Shots (on target) CRU 4 (0), SAO 4 (1) | "
                       "24' Yellow Card: G. Rojas (CRU)"));
  TickerOptions with_clock;
  with_clock.soccer_stats = with_clock.last_play = false;
  CHECK_EQ(status_text(fh, with_clock, ""), std::string("25'"));
  // Football's and baseball's switches don't touch soccer's.
  TickerOptions others_off = o;
  others_off.down_distance = others_off.baseball_count = false;
  CHECK_EQ(status_text(fh, others_off, ""), status_text(fh, o, ""));

  // Half time, Vasco (away) lead 1-0.
  GameSnapshot h = soccer_event("fixtures/event_soccer_halftime.json", kVasco);
  CHECK(h.state == GameState::IN);
  CHECK_EQ(h.soc.status, std::string("STATUS_HALFTIME"));
  CHECK_EQ(h.display_clock, std::string("45'+5'"));  // the clock stops where the half ended
  CHECK_EQ(clock_text(h), std::string("HT"));
  CHECK_EQ(soccer_situation(h), std::string("28' Lescano"));
  CHECK_EQ(status_text(h, o, ""),
           std::string("Half time | Goals VAS 28' Lescano | Possession VAS 54.8%, BOT 45.2% | "
                       "Shots (on target) VAS 8 (4), BOT 6 (1) | W-D-L VAS 8-7-12, BOT 9-8-11"));

  // Stoppage time, Internacional (home) 2-1 up. ESPN's status name flips
  // between STATUS_SECOND_HALF and STATUS_IN_PROGRESS from poll to poll.
  GameSnapshot s = soccer_event("fixtures/event_soccer_stoppage.json", kInter);
  CHECK_EQ(s.soc.status, std::string("STATUS_IN_PROGRESS"));
  CHECK_EQ(clock_text(s), std::string("90'+2'"));
  CHECK_EQ(s.team_score, 2);
  CHECK_EQ(s.opp_score, 1);
  CHECK_EQ(s.soc.goals.size(), (size_t) 3);
  CHECK(s.soc.goals[0].ours);
  CHECK(!s.soc.goals[2].ours);
  CHECK_EQ(s.soc.goals[2].name, std::string("Andre"));  // "André", folded for the panel font
  CHECK_EQ(s.soc.team_yellows, 3);
  CHECK_EQ(s.soc.opp_yellows, 4);
  CHECK_EQ(s.soc.team_reds + s.soc.opp_reds, 0);
  CHECK_EQ(soccer_situation(s), std::string("80' Andre"));
  CHECK_EQ(s.soc.last_event, std::string("85' Yellow Card: R. Garro (COR)"));
  CHECK_EQ(status_text(s, o, ""),
           std::string("Goals INT 1' Vitinho, 77' Alan Patrick; COR 80' Andre | Cards INT 3Y, COR 4Y | "
                       "Possession INT 28%, COR 72% | Shots (on target) INT 17 (7), COR 21 (6) | "
                       "85' Yellow Card: R. Garro (COR)"));
  TickerOptions quiet = o;
  quiet.soccer_stats = quiet.last_play = false;
  CHECK_EQ(status_text(s, quiet, ""), std::string("90'+2'"));

  // Second half with a red card: Mirassol (away) down to ten.
  GameSnapshot r = soccer_event("fixtures/event_soccer_second_half.json", kMirassol);
  CHECK_EQ(clock_text(r), std::string("90'"));
  CHECK_EQ(r.soc.team_reds, 1);
  CHECK_EQ(r.soc.opp_reds, 0);
  CHECK_EQ(r.soc.last_event, std::string("70' Goal: Andre Luis (MIR)"));
  // 14 characters is too wide for the row: the last word of the name stays.
  CHECK_EQ(soccer_situation(r), std::string("70' Luis"));
  CHECK(status_text(r, o, "").rfind("Goals MIR 70' Andre Luis; BRA 51' Eduardo Sasha | Cards MIR 1R | ", 0) == 0);
  GameSnapshot b = soccer_event("fixtures/event_soccer_second_half.json", kBragantino);
  CHECK_EQ(b.soc.team_reds, 0);
  CHECK_EQ(b.soc.opp_reds, 1);

  // Full time in the same game as the stoppage-time poll.
  GameSnapshot f = soccer_event("fixtures/event_soccer_full_time.json", kInter);
  CHECK(f.state == GameState::POST);
  CHECK(f.team_winner);
  CHECK_EQ(clock_text(f), std::string("FT"));
  CHECK_EQ(status_text(f, o, ""),
           std::string("Full time | Goals INT 1' Vitinho, 77' Alan Patrick; COR 80' Andre | W-D-L INT 6-10-12, COR 8-8-12"));
  CHECK_EQ(decide_splash(s, f, true).text, std::string("INT WINS!"));
  CHECK_EQ(decide_splash(s, f, true).color, (uint32_t) 0xC60000);
  GameSnapshot sc = soccer_event("fixtures/event_soccer_stoppage.json", kCorinthians);
  GameSnapshot fc = soccer_event("fixtures/event_soccer_full_time.json", kCorinthians);
  CHECK_EQ(decide_splash(sc, fc, true).text, std::string(""));
  CHECK_EQ(decide_splash(sc, fc, true, true).text, std::string("INT WINS!"));  // live modes: the winner, either side
}

static void test_soccer_finals() {
  TickerOptions o;
  // Premier League: Arsenal win 2-0 away with a stoppage-time penalty; Sunderland had a man sent off.
  GameSnapshot a = soccer_event("fixtures/event_epl_final.json", kArsenal);
  CHECK(a.state == GameState::POST);
  CHECK(a.team_winner);
  CHECK_EQ(a.soc.opp_reds, 1);
  CHECK(a.soc.goals.back().penalty);
  CHECK_EQ(status_text(a, o, ""),
           std::string("Full time | Goals ARS 58' Guimaraes, 90'+7' Saka (P) | Red cards SUN 1 | W-D-L ARS 4-0-0, SUN 1-1-2"));
  // "90'+7' Saka (P)" is 15 characters: the penalty mark gives way.
  CHECK_EQ(soccer_situation(a), std::string("90'+7' Saka"));
  CHECK_EQ(soccer_situation(a, 16), std::string("90'+7' Saka (P)"));
  GameSnapshot sun = soccer_event("fixtures/event_epl_final.json", kSunderland);
  CHECK_EQ(sun.soc.team_reds, 1);

  // MLS: a 2-2 draw. Both sides have winner false and nobody gets a splash.
  GameSnapshot d = soccer_event("fixtures/event_mls_final.json", kMiami);
  CHECK(!d.team_winner);
  CHECK_EQ(d.team_score, 2);
  CHECK_EQ(d.opp_score, 2);
  CHECK_EQ(clock_text(d), std::string("FT"));
  CHECK_EQ(status_text(d, o, ""),
           std::string("Full time | Goals MIA 24' Messi, 74' Suarez; SD 12' Dreyer, 82' Dreyer | W-D-L MIA 12-10-4, SD 8-7-11"));
  GameSnapshot live = d;
  live.state = GameState::IN;
  CHECK_EQ(decide_splash(live, d, true).text, std::string(""));
  CHECK_EQ(decide_splash(live, d, true, true).text, std::string(""));

  // Champions League final on penalties: 1-1, PSG win the shootout 4-3.
  GameSnapshot p = soccer_event("fixtures/event_soccer_pens.json", kArsenal);
  CHECK_EQ(p.soc.status, std::string("STATUS_FINAL_PEN"));
  CHECK_EQ(p.soc.team_shootout, 3);
  CHECK_EQ(p.soc.opp_shootout, 4);
  CHECK_EQ(p.soc.goals.size(), (size_t) 2);  // shootout kicks are not goals
  CHECK_EQ(clock_text(p), std::string("PENS"));
  CHECK_EQ(p.soc.last_event, std::string("Shootout Penalty - Scored: L. Beraldo (PSG)"));
  CHECK_EQ(status_text(p, o, ""),
           std::string("PSG win 4-3 on penalties | UEFA Champions League, Final | Goals ARS 6' Havertz; PSG 65' Dembele (P)"));
  GameSnapshot pl = p;
  pl.state = GameState::IN;
  pl.soc.status = "STATUS_SHOOTOUT";
  CHECK_EQ(clock_text(pl), std::string("PENS 3-4"));
  CHECK_EQ(decide_splash(pl, p, true).text, std::string(""));
  CHECK_EQ(decide_splash(pl, p, true, true).text, std::string("PSG WINS!"));
  GameSnapshot psg = soccer_event("fixtures/event_soccer_pens.json", kPsg);
  GameSnapshot psg_live = psg;
  psg_live.state = GameState::IN;
  CHECK_EQ(decide_splash(psg_live, psg, true).text, std::string("PSG WINS!"));

  // World Cup round of 32 after extra time, with an own goal at 111'.
  GameSnapshot e = soccer_event("fixtures/event_soccer_aet.json", kArgentina);
  CHECK_EQ(clock_text(e), std::string("AET"));
  CHECK(e.soc.goals.back().own_goal);
  CHECK(e.soc.goals.back().ours);  // an own goal counts for the side it helped
  CHECK_EQ(e.soc.goals.back().name, std::string("Borges"));
  CHECK_EQ(status_text(e, o, ""),
           std::string("After extra time | FIFA World Cup, Round of 32 | Goals ARG 29' Messi, 92' Martinez, "
                       "111' Borges (OG); CPV 59' Duarte, 103' Lopes Cabral"));
  CHECK_EQ(soccer_situation(e), std::string("111' Borges"));
  GameSnapshot og = e;
  og.soc.goals.back().clock = "55'";
  CHECK_EQ(soccer_situation(og), std::string("55' Borges"));  // "55' Borges OG" is 13
  CHECK_EQ(soccer_situation(og, 13), std::string("55' Borges OG"));
  og.soc.goals.back().name = "Hany";
  CHECK_EQ(soccer_situation(og), std::string("55' Hany OG"));

  // A name that doesn't fit after the minute: the added time goes first, then
  // the minute, and the name is cut only when it is too long by itself.
  auto goal = [&](const char *clock, const char *name, size_t max = 12) {
    GameSnapshot g = e;
    g.soc.goals.back() = SoccerGoal();
    g.soc.goals.back().clock = clock;
    g.soc.goals.back().name = name;
    return soccer_situation(g, max);
  };
  CHECK_EQ(goal("45'+3'", "Bellingham", 17), std::string("45'+3' Bellingham"));
  CHECK_EQ(goal("45'+3'", "Bellingham", 16), std::string("45' Bellingham"));
  CHECK_EQ(goal("45'+3'", "Bellingham", 14), std::string("45' Bellingham"));
  CHECK_EQ(goal("45'+3'", "Bellingham", 13), std::string("Bellingham"));
  CHECK_EQ(goal("45'+3'", "Bellingham"), std::string("Bellingham"));  // the panel's row
  CHECK_EQ(goal("45'", "Bellingham"), std::string("Bellingham"));
  CHECK_EQ(goal("45'+3'", "Lescano"), std::string("45' Lescano"));
  CHECK_EQ(goal("90'+7'", "Alan Patrick"), std::string("90' Patrick"));
  CHECK_EQ(goal("45'+3'", "Havertz"), std::string("45' Havertz"));
  CHECK_EQ(goal("45'+3'", "Messi"), std::string("45'+3' Messi"));  // 12 characters fit
  CHECK_EQ(goal("45'+3'", "Alexander-Arnold"), std::string("Alexander-Ar"));
  CHECK_EQ(goal("45'+3'", ""), std::string("45'+3'"));  // ESPN names no scorer yet

  // Extra time while it is played (no recording yet: built from the final).
  GameSnapshot et = e;
  et.state = GameState::IN;
  et.soc.status = "STATUS_SECOND_HALF_EXTRA_TIME";
  et.period = 3;
  et.display_clock = "105'+1'";
  CHECK_EQ(clock_text(et), std::string("ET 105'+1'"));
  et.period = 4;
  et.display_clock = "120'+12'";
  CHECK_EQ(clock_text(et), std::string("120'+12'"));
  et.period = 3;
  et.soc.status = "STATUS_HALFTIME_ET";
  CHECK_EQ(clock_text(et), std::string("ET HT"));
  GameSnapshot x;
  CHECK(!parse_event_str(slurp("fixtures/event_soccer_aet.json"), Sport::SOCCER, kArsenal, x));  // not in it
  CHECK(!parse_event_str(slurp("fixtures/event_soccer_aet.json"), Sport::SOCCER, kArgentina, x, "760501"));  // some other event
}

static void test_soccer_splash() {
  GameSnapshot prev = soccer_event("fixtures/event_soccer_stoppage.json", kInter);
  auto after = [&](int us, int them) {
    GameSnapshot c = prev;
    c.team_score += us;
    c.opp_score += them;
    return c;
  };
  CHECK_EQ(decide_splash(prev, after(1, 0), true).text, std::string("GOAL!"));
  CHECK_EQ(decide_splash(prev, after(1, 0), true).color, (uint32_t) 0xC60000);
  CHECK_EQ(decide_splash(prev, after(0, 1), true).text, std::string("COR GOAL"));
  CHECK_EQ(decide_splash(prev, after(0, 1), false).text, std::string(""));
  CHECK_EQ(decide_splash(prev, after(1, 0), true, true).text, std::string("INT GOAL"));
  CHECK_EQ(decide_splash(prev, after(0, 0), true).text, std::string(""));
  CHECK_EQ(decide_splash(prev, after(-1, 0), true).text, std::string(""));  // a goal taken back
  GameSnapshot pre = prev;
  pre.state = GameState::PRE;
  CHECK_EQ(decide_splash(pre, after(1, 0), true).text, std::string(""));
  for (const char *word : {"GOAL!", "REMO GOAL", "INT WINS!"})
    CHECK(strlen(word) <= 10);
}

static void test_soccer_text_helpers() {
  CHECK_EQ(ascii_fold("Guimar\xC3\xA3" "es"), std::string("Guimaraes"));
  CHECK_EQ(ascii_fold("Gy\xC3\xB6keres"), std::string("Gyokeres"));
  CHECK_EQ(ascii_fold("\xC3\x98" "degaard"), std::string("Odegaard"));
  CHECK_EQ(ascii_fold("Demb\xC3\xA9l\xC3\xA9"), std::string("Dembele"));
  CHECK_EQ(ascii_fold("\xC5\x81ukasz \xC5\x9E" "ahin"), std::string("Lukasz Sahin"));
  CHECK_EQ(ascii_fold("\xC8\x98tefan"), std::string("Stefan"));
  CHECK_EQ(ascii_fold("O\xE2\x80\x99Reilly"), std::string("O'Reilly"));
  CHECK_EQ(ascii_fold("Stra\xC3\x9F" "e \xC3\x86"), std::string("Strasse AE"));
  CHECK_EQ(ascii_fold("Plain ASCII 1-0"), std::string("Plain ASCII 1-0"));
  CHECK_EQ(ascii_fold("bad\xFF\xC3"), std::string("bad"));
  CHECK_EQ(ascii_fold("\xE6\x97\xA5\xE6\x9C\xAC"), std::string(""));
  CHECK_EQ(soccer_board_record("6-10-12"), std::string("6-10-12"));
  CHECK_EQ(soccer_board_record("12-10-12"), std::string("46 pts"));  // too wide under a logo
  CHECK_EQ(soccer_board_record(""), std::string(""));
  CHECK_EQ(soccer_board_record("999-999-999"), std::string("3996 pts"));
  // A count past three digits (the fuzzer's 1068893704 overflowed 3 * w).
  CHECK_EQ(soccer_board_record("1068893704-1-1"), std::string("1068893704-1-1"));
  CHECK_EQ(hockey_board_record("30-12-5"), std::string("30-12-5"));
  CHECK_EQ(hockey_board_record("30-12-10"), std::string("70 pts"));  // too wide under a logo
  CHECK_EQ(hockey_board_record("44-30"), std::string("44-30"));
  CHECK_EQ(hockey_board_record(""), std::string(""));
  CHECK_EQ(hockey_board_record("1068893704-1-1"), std::string("1068893704-1-1"));
  CHECK_EQ(soccer_board_record("12-2147483648-1"), std::string("12-2147483648-1"));
}

// A club's next game across its league and cups (team endpoints recorded
// 2026-10-08: Arsenal's league game is on 10/10, its Champions League game
// on 10/13, and it is not in the Europa League).
// NWSL on the MLS board (fixtures/README.md): the 2026 final, Kansas City
// 2-1 at Washington with two stoppage-time goals; Kansas City's team read
// after the season and its 2026 schedule. Expected values are read off the
// documents by hand: 16 wins, 5 draws and 9 losses in the regular season,
// then three playoff wins.
#if LEAGUE_NWSL()
static void test_nwsl() {
  const uint32_t kCurrent = 20907, kSpirit = 15365, kRacing = 20905;
  CHECK_EQ(team_url(League::NWSL, kCurrent),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/usa.nwsl/teams/20907"));
  CHECK_EQ(schedule_url(League::NWSL, kCurrent),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/usa.nwsl/teams/20907/schedule?fixture=true"));
  CHECK_EQ(team_logo_url(League::NWSL, kCurrent, "KC"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/soccer/500-dark/20907.png&w=64&h=64"));
  CHECK(league_by_key("nwsl") != nullptr && league_by_key("nwsl")->league == League::NWSL);
  CHECK(league_sport(League::NWSL) == Sport::SOCCER);
  CHECK_EQ(league_live_name(League::NWSL), std::string("NWSL"));
  CHECK_EQ(std::string(recap_league_word((uint8_t) League::NWSL)), std::string("NWSL"));
  CHECK_EQ(league_cup_count(League::NWSL), (size_t) 0);
  // The last value firmware up to v2026.12 has room to save.
  CHECK(league_bit(League::NWSL) == 0x8000);
  int nwsl = 0;
  bool racing = false;
  for (size_t i = 0; i < kTeamCount; i++) {
    const Team &t = kTeams[i];
    nwsl += t.league == League::NWSL;
    if (t.league == League::NWSL && t.espn_id == kRacing) {
      racing = std::string(t.abbr) == "LOU";
      CHECK_EQ(team_option(t), std::string("NWSL: Racing Louisville FC"));
    }
  }
  CHECK_EQ(nwsl, 16);
  CHECK(racing);

  // The final, from both sides.
  TickerOptions o;
  GameSnapshot k = soccer_event("fixtures/event_nwsl_final.json", kCurrent);
  CHECK(k.state == GameState::POST);
  CHECK(k.team_winner);
  CHECK(!k.team_home);
  CHECK_EQ(k.team_score, 2);
  CHECK_EQ(k.opp_score, 1);
  CHECK_EQ(k.opp_abbr, std::string("WAS"));
  CHECK_EQ(clock_text(k), std::string("FT"));
  CHECK_EQ(k.soc.goals.size(), (size_t) 3);
  CHECK_EQ(status_text(k, o, ""), std::string("Full time | NWSL, Championship | Goals KC 54' DiBernardo, 90'+7' Debinha; "
                                              "WAS 90'+8' Rodman"));
  GameSnapshot w = soccer_event("fixtures/event_nwsl_final.json", kSpirit);
  CHECK(!w.team_winner && w.team_home);
  CHECK_EQ(w.team_score, 1);
  // Two 45-minute halves, like any soccer league.
  CHECK(espn::detail::regulation(League::NWSL).periods == 2 && espn::detail::regulation(League::NWSL).period_s == 2700);

  // After the season: the team read names no next game, and its record is
  // the regular season's, W-D-L.
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_nwsl_kc.json"), s));
  CHECK(s.event_id.empty());
  CHECK_EQ(s.team_color, std::string("cf3339"));
  CHECK_EQ(s.team_record, std::string("16-5-9"));

  // The season recap: the playoff rounds are named "Playoffs - Championship".
  SeasonRead r;
  CHECK(parse_season_str(slurp("fixtures/schedule_nwsl_kc_2026.json"), kCurrent, r));
  CHECK_EQ(r.year, 2026);
  CHECK_EQ(season_record(r, Sport::SOCCER, ""), std::string("16-5-9"));
  CHECK(r.post && r.post_won);
  CHECK_EQ(std::string(r.round), std::string("Championship"));
  CHECK_EQ(recap_body(r, Sport::SOCCER, ""), std::string("16-5-9\nwon Championship"));
  CHECK_EQ(season_round("", "Playoffs - Quarterfinals"), std::string("Quarterfinals"));
}
#endif

static void test_soccer_cups() {
  CHECK_EQ(team_url(League::EPL, kArsenal, "uefa.champions"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/uefa.champions/teams/359"));
  CHECK_EQ(event_url(League::EPL, "401915417", "uefa.champions"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/uefa.champions/scoreboard/401915417"));
  CHECK_EQ(team_url(League::MLS, kMiami, "concacaf.champions"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/concacaf.champions/teams/20232"));
  CHECK_EQ(event_url(League::EPL, "401879268", nullptr), event_url(League::EPL, "401879268"));
  CHECK_EQ(team_url(League::NFL, 6, nullptr), team_url(League::NFL, 6));
  CHECK_EQ(std::string(league_cup(League::EPL, 0)), std::string("uefa.champions"));
  CHECK_EQ(std::string(league_cup(League::EPL, 2)), std::string("uefa.europa.conf"));
  CHECK(league_cup(League::EPL, 3) == nullptr);
  CHECK_EQ(std::string(league_cup(League::MLS, 0)), std::string("concacaf.champions"));
  CHECK_EQ(league_cup_count(League::EPL), (size_t) 3);
  CHECK_EQ(league_cup_count(League::MLS), (size_t) 1);
  CHECK_EQ(league_cup_count(League::NFL), (size_t) 0);
  CHECK_EQ(league_cup_count(League::MLB), (size_t) 0);

  std::vector<Schedule> comps(4);
  CHECK(parse_team_str(slurp("fixtures/team_epl_ars.json"), comps[0]));
  CHECK(parse_team_str(slurp("fixtures/team_ucl_ars.json"), comps[1]));
  CHECK(parse_team_str(slurp("fixtures/team_uel_ars.json"), comps[2]));
  for (size_t i = 0; i < comps.size(); i++) {
    adopt_league(comps[i], League::EPL);
    adopt_comp(comps[i], i == 0 ? nullptr : league_cup(League::EPL, i - 1));
  }
  CHECK_EQ(comps[1].event_id, std::string("401915417"));
  CHECK_EQ(comps[1].kickoff_epoch, parse_iso8601_z("2026-10-13T19:00Z"));
  CHECK(comps[2].valid);  // not in the Europa League: a good read with no game
  CHECK(comps[2].event_id.empty());
  CHECK(!comps[3].valid);  // the Conference League not read yet

  int64_t league_ko = parse_iso8601_z("2026-10-10T11:30Z");
  // Before the league game: it is first.
  CHECK_EQ(pick_schedule(comps, parse_iso8601_z("2026-10-08T00:00Z"), ""), 0);
  // While it is on, and just after, ESPN still names it: it stays.
  CHECK_EQ(pick_schedule(comps, league_ko + 2 * 3600, ""), 0);
  // Seen to finish, or long over: the cup game is next.
  CHECK_EQ(pick_schedule(comps, league_ko + 2 * 3600, "401879268"), 1);
  CHECK_EQ(pick_schedule(comps, league_ko + 5 * 3600, ""), 1);
  // A cup game first in the week.
  std::vector<Schedule> early = comps;
  early[1].kickoff_epoch = league_ko - 3 * 86400;
  CHECK_EQ(pick_schedule(early, parse_iso8601_z("2026-10-06T00:00Z"), ""), 1);
  // Same kickoff: the league's read wins.
  early[1].kickoff_epoch = league_ko;
  CHECK_EQ(pick_schedule(early, 0, ""), 0);
  // Nothing else: a game that is over is still better than none.
  std::vector<Schedule> only_over = {comps[0], comps[2]};
  CHECK_EQ(pick_schedule(only_over, league_ko + 10 * 3600, ""), 0);
  // No read names a game (an off season): none.
  std::vector<Schedule> none = {comps[2], comps[3]};
  CHECK_EQ(pick_schedule(none, 0, ""), -1);
  CHECK_EQ(pick_schedule(std::vector<Schedule>{}, 0, ""), -1);
  // The league read had no game but a cup does (MLS's winter, the CONCACAF Champions Cup).
  std::vector<Schedule> cup_only = {comps[2], comps[1]};
  CHECK_EQ(pick_schedule(cup_only, 0, ""), 1);

  // The boot cache has no room for the cup: a cup game saves a blank record
  // that never loads, so an older league game cannot come back either.
  TeamCache c{};
  c.team_id = 99;
  CHECK(team_cache_save(comps[1], League::EPL, kArsenal, league_ko, c));
  CHECK_EQ(c.team_id, (uint32_t) 0);
  Schedule loaded;
  CHECK(!team_cache_load(c, League::EPL, kArsenal, league_ko, loaded));
  CHECK(team_cache_save(comps[0], League::EPL, kArsenal, league_ko - 86400, c));
  CHECK(team_cache_load(c, League::EPL, kArsenal, league_ko - 3600, loaded));
  CHECK_EQ(loaded.event_id, std::string("401879268"));
  CHECK(loaded.comp_slug == nullptr);
}

// NBA (preseason) and WNBA (semifinal) single-event documents recorded
// 2026-10-07 (see fixtures/README.md).
static const uint32_t kPacers = 11, kWolves = 16, kThunder = 25, kBlazers = 22, kDream = 20, kLiberty = 9;

static GameSnapshot hoops_event(const char *file, uint32_t team) {
  GameSnapshot s;
  std::string json = slurp(file);
  CHECK(parse_event_str(json, Sport::BASKETBALL, team, s, root_id(json)));
  return s;
}

static void test_nba_urls() {
  CHECK_EQ(team_url(League::NBA, 11), std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/nba/teams/11"));
  CHECK_EQ(event_url(League::WNBA, "401918297"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/wnba/scoreboard/401918297"));
  CHECK_EQ(team_logo_url(League::NBA, 11, "IND"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nba/500-dark/scoreboard/ind.png&w=64&h=64"));
  CHECK_EQ(team_logo_url(League::WNBA, 129689, "GS"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/wnba/500-dark/gs.png&w=64&h=64"));
  CHECK_EQ(std::string(league_key(League::NBA)), std::string("nba"));
  CHECK_EQ(std::string(league_key(League::WNBA)), std::string("wnba"));
  for (const char *key : {"nba", "wnba"}) {
    const LeagueInfo *l = league_by_key(key);
    CHECK(l != nullptr && !l->season_list && l->linger_min == 30);
    CHECK(l != nullptr && l->sport == Sport::BASKETBALL);
  }
  int nba = 0, wnba = 0;
  for (size_t i = 0; i < kTeamCount; i++) {
    const Team &t = kTeams[i];
    nba += t.league == League::NBA;
    wnba += t.league == League::WNBA;
    if (t.league == League::NBA && t.espn_id == kPacers)
      CHECK_EQ(team_option(t), std::string("NBA: Indiana Pacers"));
    if (t.league == League::WNBA && t.espn_id == kLiberty)
      CHECK_EQ(team_option(t), std::string("WNBA: New York Liberty"));
  }
  CHECK_EQ(nba, 30);
  CHECK(wnba >= 13);
}

// The G League on the NBA's board (fixtures/README.md). No game was live
// while these were recorded, so the overtime below is by hand: the recorded
// final put back in play with the clock ESPN's own play list has, counting
// down from 99 minutes.
#if LEAGUE_GLEAGUE()
constexpr uint32_t kRipCity = 128019, kValley = 129713, kSwarm = 9;

static GameSnapshot gleague_overtime(const char *clock, int away, int home) {
  JsonDocument doc;
  CHECK(!deserializeJson(doc, slurp("fixtures/event_gleague_ot_final.json")));
  JsonObject status = doc["status"];
  status["displayClock"] = clock;
  status["type"]["name"] = "STATUS_IN_PROGRESS";
  status["type"]["state"] = "in";
  status["type"]["completed"] = false;
  status["type"]["shortDetail"] = std::string(clock) + " - OT";
  JsonArray sides = doc["competitions"][0]["competitors"];
  for (JsonObject c : sides) {
    const int score = c["homeAway"] == "home" ? home : away;
    c["score"] = std::to_string(score);
    c["linescores"][4]["value"] = score - 115;
    c.remove("winner");
  }
  std::string json;
  serializeJson(doc, json);
  GameSnapshot g;
  CHECK(parse_event_str(json, Sport::BASKETBALL, kRipCity, g, "401914690"));
  return g;
}

static void test_gleague() {
  const std::string base = "https://site.api.espn.com/apis/site/v2/sports/basketball/nba-development";
  CHECK_EQ(team_url(League::GLEAGUE, kRipCity), base + "/teams/128019");
  CHECK_EQ(event_url(League::GLEAGUE, "401914690"), base + "/scoreboard/401914690");
  const LeagueInfo *l = league_by_key("gleague");
  CHECK(l != nullptr && l->league == League::GLEAGUE && l->sport == Sport::BASKETBALL && !l->season_list);
  CHECK_EQ((int) League::GLEAGUE, 30);  // saved on panels: never renumbered
  CHECK_EQ(league_live_name(League::GLEAGUE), std::string("G League"));
  CHECK_EQ(std::string(recap_league_word((uint8_t) League::GLEAGUE)), std::string("G League"));

  // The 31 clubs of 2026-27, by the league's own short codes: four letters
  // fit beside a logo, and ESPN has "RCITY" and "VALLEY".
  int clubs = 0;
  for (size_t i = 0; i < kTeamCount; i++) {
    const Team &t = kTeams[i];
    if (t.league != League::GLEAGUE)
      continue;
    clubs++;
    CHECK(strlen(t.abbr) <= 4);
    CHECK(strstr(t.name, "Ignite") == nullptr && strstr(t.name, "United") == nullptr);
    if (t.espn_id == kRipCity)
      CHECK_EQ(std::string(t.abbr) + " " + team_option(t), std::string("RCR G League: Rip City Remix"));
    if (t.espn_id == kValley)
      CHECK_EQ(std::string(t.abbr), std::string("VAL"));
  }
  CHECK_EQ(clubs, 31);

  // Logos: most sit under /scoreboard/, two have an address of their own, and
  // Rip City's is with the plain ones. All of them come at 64 by 64.
  const std::string logos = "https://a.espncdn.com/combiner/i?img=/i/teamlogos/nba-development/500-dark/";
  CHECK_EQ(team_logo_url(League::GLEAGUE, kSwarm, "GBO"), logos + "scoreboard/gbo.png&w=64&h=64");
  CHECK_EQ(team_logo_url(League::GLEAGUE, kValley, "VAL"), logos + "scoreboard/valley.png&w=64&h=64");
  CHECK_EQ(team_logo_url(League::GLEAGUE, kRipCity, "RCR"), logos + "rcity.png&w=64&h=64");
  CHECK_EQ(team_logo_url(League::GLEAGUE, 22, "CVL"),
           std::string("https://a.espncdn.com/combiner/i?img=/guid/ed81f2d5-eaa5-343d-5b76-c685a731f733/logos/"
                       "default-dark.png&w=64&h=64"));

  // The next game, MCC at NOB on 12/27, and a club with no color.
  GameSnapshot pre = hoops_event("fixtures/event_gleague_pre.json", 7);
  CHECK(pre.state == GameState::PRE && pre.team_home);
  CHECK_EQ(pre.team_logo, team_logo_url(League::GLEAGUE, 7, "NOB"));
  CHECK_EQ(pre.nba.ot_played, -1);
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_gleague_val.json"), s));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-12-27T22:00Z"));
  CHECK_EQ(s.opp_abbr, std::string("MXC"));
  CHECK_EQ(s.team_color, std::string(""));
  CHECK_EQ(s.team_record, std::string("2-0"));

  // RCR 123, SAN 119 on 12/12, tied at 115 after regulation: the first to
  // 122 won it.
  TickerOptions o;
  GameSnapshot f = hoops_event("fixtures/event_gleague_ot_final.json", kRipCity);
  CHECK(f.state == GameState::POST && f.team_winner && !f.team_home);
  CHECK_EQ(f.team_abbr, std::string("RCR"));
  CHECK_EQ(f.team_logo, team_logo_url(League::GLEAGUE, kRipCity, "RCR"));
  CHECK_EQ(f.team_color, std::string(""));  // the board draws the default white
  CHECK_EQ(f.period, 5);
  CHECK_EQ(clock_text(f), std::string("Final/OT"));
  // ESPN sent "0-0" for both, as for every game of the Tip-Off Tournament.
  CHECK(f.team_record.empty() && f.opp_record.empty());
  CHECK_EQ(status_text(f, o, ""), std::string("Final/OT"));
  CHECK_EQ(f.nba.ot_played, -1);

  // Nor on a day's finals, seven of them.
  LiveList live;
  FinalList day;
  std::string body = slurp("fixtures/day_gleague_20261213.json");
  CHECK(parse_live_games(body, live, nullptr, &day));
  CHECK_EQ(day.size(), (size_t) 7);
  for (const auto &g : day)
    CHECK(g.away_record.empty() && g.home_record.empty());
  // Maine kept a "1-0" all through it. The NBA's Play-In, the same season
  // type, keeps its records.
  JsonDocument stray;
  CHECK(!deserializeJson(stray, slurp("fixtures/event_gleague_ot_final.json")));
  stray["competitions"][0]["competitors"][0]["records"][0]["summary"] = "1-0";
  stray["competitions"][0]["competitors"][1]["records"][0]["summary"] = "44-38";
  body.clear();
  serializeJson(stray, body);
  GameSnapshot kept;
  CHECK(parse_event_str(body, Sport::BASKETBALL, kRipCity, kept, "401914690"));
  CHECK_EQ(kept.team_record + kept.opp_record, std::string("44-38"));

  // In that overtime there is no clock, only the score to reach.
  for (const char *clock : {"1:36:29", "96:29"}) {
    GameSnapshot g = gleague_overtime(clock, 119, 117);
    CHECK_EQ(g.nba.ot_played, 151);
    CHECK(g.team_record.empty() && g.opp_record.empty());
    CHECK_EQ(clock_text(g), std::string("OT to 122"));
    CHECK(g.display_clock.empty());
    CHECK(status_text(g, o, "").find(":29") == std::string::npos);
    CHECK_EQ(status_text(g, o, "").substr(0, 9), std::string("OT to 122"));
    CHECK(in_action(g, League::GLEAGUE));
  }
  CHECK_EQ(gleague_overtime("1:39:00", 115, 115).nba.ot_played, 0);
  // A made-up clock past any overtime doesn't wrap.
  CHECK_EQ(gleague_overtime("0:00", 119, 117).nba.ot_played, 999);
  CHECK_EQ(gleague_overtime("99999:59:59", 119, 117).nba.ot_played, 0);

  // ESPN's names for its December tournament and its playoffs.
  for (const char *name : {"Winter Showcase - Championship", "Tip-Off Tournament", "East 1st Round"})
    CHECK_EQ(short_game_name(name), std::string(name));

  // The 2026 finals: Greensboro won the second game and the series.
  GameSnapshot w = hoops_event("fixtures/event_gleague_finals.json", kSwarm);
  CHECK_EQ(w.game_name, std::string("G League Finals - Game 2"));
  CHECK_EQ(w.nba.series, std::string("GBO wins series 2-0"));
  CHECK_EQ(basketball_series(w), std::string("GBO lead 2-0"));
  SeasonRead r;
  CHECK(parse_season_str(slurp("fixtures/schedule_gleague_gbo_2026_post.json"), kSwarm, r));
  CHECK(r.post && r.post_won);
  CHECK_EQ(std::string(r.round), std::string("G League Finals"));

  GameLeaders gl;
  CHECK(parse_summary_str(slurp("fixtures/summary_gleague_ot.json"), Sport::BASKETBALL, kRipCity, "401914690",
                          LeadersStage::FINAL, gl));
  CHECK(gl.valid && gl.any());
}
#endif

static void test_nba_team() {
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_nba_ind.json"), s));
  CHECK_EQ(s.event_id, std::string("401914123"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-10-07T23:00Z"));
  CHECK_EQ(s.team_color, std::string("0c2340"));
  CHECK_EQ(s.team_record, std::string("0-0"));
  Schedule w;
  CHECK(parse_team_str(slurp("fixtures/team_wnba_ny.json"), w));
  CHECK_EQ(w.event_id, std::string("401918297"));
  CHECK_EQ(w.kickoff_epoch, parse_iso8601_z("2026-10-07T23:30Z"));
  CHECK_EQ(w.team_color, std::string("86cebc"));
  CHECK_EQ(w.team_record, std::string("26-18"));
}

static void test_nba_live() {
  // 8:27 in the 3rd, IND 74 MIN 73. IND is home.
  GameSnapshot g = hoops_event("fixtures/event_nba_live.json", kPacers);
  CHECK(g.valid);
  CHECK(g.sport == Sport::BASKETBALL);
  CHECK(g.state == GameState::IN);
  CHECK(g.team_home);
  CHECK_EQ(g.team_abbr, std::string("IND"));
  CHECK_EQ(g.opp_abbr, std::string("MIN"));
  CHECK_EQ(g.team_score, 74);
  CHECK_EQ(g.opp_score, 73);
  CHECK_EQ(g.period, 3);
  CHECK_EQ((int) g.nba.regulation, 4);
  CHECK(g.nba.phase == Phase::PLAY);
  CHECK_EQ(g.nba.series, std::string(""));
  CHECK_EQ((int) g.nba.team_wins, -1);
  CHECK_EQ(g.possession, 0);
  CHECK_EQ(g.team_timeouts, 0);
  CHECK_EQ(g.team_logo, std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nba/500-dark/scoreboard/ind.png&w=64&h=64"));
  CHECK_EQ(clock_text(g), std::string("8:27 3rd"));
  CHECK_EQ(basketball_series(g), std::string(""));
  const std::string play = "Jaden McDaniels makes 14-foot driving floating jump shot (Jonathan Kuminga assists)";
  CHECK_EQ(g.last_play, play);
  TickerOptions o;
  o.clock = false;
  CHECK_EQ(status_text(g, o, ""), play);
  TickerOptions clock = o;
  clock.clock = true;
  CHECK_EQ(status_text(g, clock, ""), "8:27 - 3rd | " + play);
  TickerOptions quiet = o;
  quiet.last_play = false;
  CHECK_EQ(status_text(g, quiet, ""), std::string("8:27 - 3rd"));

  // Under a minute ESPN sends tenths and no minutes.
  GameSnapshot c = hoops_event("fixtures/event_nba_clock.json", kThunder);
  CHECK_EQ(c.display_clock, std::string("12.3"));
  CHECK_EQ(clock_text(c), std::string("12.3 1st"));
  CHECK_EQ(status_text(c, o, ""), std::string("Brayden Burries makes 17-foot pullup jump shot"));

  // Between quarters: the clock row names the break, the ticker the records.
  GameSnapshot e = hoops_event("fixtures/event_nba_end.json", kThunder);
  CHECK(e.nba.phase == Phase::END_PERIOD);
  CHECK_EQ(clock_text(e), std::string("End 1st"));
  CHECK_EQ(status_text(e, o, ""), std::string("FG OKC 62%, MIL 48% | 3PT OKC 7/13, MIL 5/16 | Rebounds OKC 12, MIL 14"));

  // Overtime, from the period number: OT is period 5 with four quarters.
  GameSnapshot ot = g;
  ot.period = 5;
  CHECK_EQ(clock_text(ot), std::string("8:27 OT"));
  ot.period = 6;
  CHECK_EQ(clock_text(ot), std::string("8:27 2OT"));
  ot.nba.phase = Phase::END_PERIOD;
  CHECK_EQ(clock_text(ot), std::string("End 2OT"));
  ot.period = 4;
  CHECK_EQ(clock_text(ot), std::string("End 4th"));
  ot.nba.phase = Phase::OTHER;
  ot.short_detail = "Delayed";
  CHECK_EQ(clock_text(ot), std::string("Delayed"));
}

static void test_wnba_live() {
  // A semifinal, ATL leads the series 1-0: 4.5 left in the 2nd.
  GameSnapshot g = hoops_event("fixtures/event_wnba_live.json", kLiberty);
  CHECK(g.state == GameState::IN);
  CHECK(!g.team_home);
  CHECK_EQ(g.team_abbr, std::string("NY"));
  CHECK_EQ(g.team_score, 54);
  CHECK_EQ(g.opp_score, 56);
  CHECK_EQ(clock_text(g), std::string("4.5 2nd"));
  CHECK_EQ(g.nba.series, std::string("ATL leads series 1-0"));
  CHECK_EQ((int) g.nba.team_wins, 0);
  CHECK_EQ((int) g.nba.opp_wins, 1);
  CHECK_EQ(basketball_series(g), std::string("ATL lead 1-0"));
  CHECK_EQ(g.team_logo, std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/wnba/500-dark/ny.png&w=64&h=64"));
  TickerOptions o;
  o.clock = false;
  CHECK_EQ(status_text(g, o, ""), std::string("Rhyne Howard makes 23-foot three point jumper (Jordin Canada assists)"));
  GameSnapshot a = hoops_event("fixtures/event_wnba_live.json", kDream);
  CHECK_EQ((int) a.nba.team_wins, 1);
  CHECK_EQ(basketball_series(a), std::string("ATL lead 1-0"));

  GameSnapshot h = hoops_event("fixtures/event_wnba_half.json", kLiberty);
  CHECK(h.nba.phase == Phase::HALFTIME);
  CHECK_EQ(clock_text(h), std::string("Halftime"));
  CHECK_EQ(status_text(h, o, ""), std::string("ATL leads series 1-0"));

  // The game went to overtime: period 5, "20.8 - OT".
  GameSnapshot ot = hoops_event("fixtures/event_wnba_ot.json", kDream);
  CHECK_EQ(ot.period, 5);
  CHECK_EQ(clock_text(ot), std::string("20.8 OT"));
  CHECK_EQ(basketball_series(ot), std::string("ATL lead 1-0"));

  // ESPN had not counted this game in the series yet when it went final.
  GameSnapshot f = hoops_event("fixtures/event_wnba_final.json", kDream);
  CHECK(f.state == GameState::POST);
  CHECK_EQ(f.team_score, 101);
  CHECK_EQ(f.opp_score, 98);
  CHECK_EQ(status_text(f, o, ""), std::string("Final/OT | ATL leads series 1-0"));
  CHECK_EQ(decide_splash(ot, f, true).text, std::string("ATL WINS!"));
  CHECK_EQ(decide_splash(ot, f, true).color, (uint32_t) 0xe31837);
  GameSnapshot ny_ot = hoops_event("fixtures/event_wnba_ot.json", kLiberty);
  GameSnapshot ny_f = hoops_event("fixtures/event_wnba_final.json", kLiberty);
  CHECK_EQ(decide_splash(ny_ot, ny_f, true).text, std::string(""));
  CHECK_EQ(decide_splash(ny_ot, ny_f, true, true).text, std::string("ATL WINS!"));

  // The short series line fits the 12-character situation row.
  GameSnapshot s = g;
  s.nba.team_wins = s.nba.opp_wins = 2;
  CHECK_EQ(basketball_series(s), std::string("Series 2-2"));
  s.team_abbr = "UTAH";
  s.nba.team_wins = 3;
  CHECK_EQ(basketball_series(s), std::string("UTAH up 3-2"));
}

static void test_nba_pre_post() {
  GameSnapshot p = hoops_event("fixtures/event_nba_pre.json", kBlazers);
  CHECK(p.state == GameState::PRE);
  CHECK_EQ(p.odds, std::string("POR -14.5"));
  CHECK_EQ(p.over_under, std::string("216.5"));
  CHECK_EQ(p.tv, std::string("NBA TV"));
  TickerOptions o;
  CHECK_EQ(status_text(p, o, "Today 10:00 PM"),
           std::string("Today 10:00 PM | POR -14.5 | O/U 216.5 | NBA TV | Moda Center"));
  TickerOptions no_odds;
  no_odds.odds = false;
  CHECK_EQ(status_text(p, no_odds, ""), std::string("10/7 - 10:00 PM EDT | Moda Center"));
  // A single 64-wide panel has no room for the records, so the ticker carries them
  TickerOptions narrow = no_odds;
  narrow.records = true;
  CHECK_EQ(status_text(p, narrow, ""), std::string("10/7 - 10:00 PM EDT | POR 0-0, GS 1-1 | Moda Center"));
  CHECK_EQ(basketball_series(p), std::string(""));
  // A preseason game lists no leaders; a regular-season one lists points per
  // game, and an arena has no forecast
  CHECK_EQ(p.team_leader, std::string(""));
  GameSnapshot m = hoops_event("fixtures/event_nba_pre_leaders.json", 14);  // MIA at CHA
  CHECK_EQ(m.team_leader, std::string("Antetokounmpo 35.0 PPG"));
  CHECK_EQ(m.opp_leader, std::string("Allen 21.0 PPG"));
  CHECK_EQ(m.weather, std::string(""));
  CHECK_EQ((int) m.week, 0);
  CHECK_EQ(status_text(m, no_odds, ""),
           std::string("10/24 - 6:00 PM EDT | Antetokounmpo 35.0 PPG | Allen 21.0 PPG | Spectrum Center"));

  GameSnapshot f = hoops_event("fixtures/event_nba_final.json", kPacers);
  CHECK(f.state == GameState::POST);
  CHECK(f.team_winner);
  CHECK_EQ(f.team_score, 123);
  CHECK_EQ(f.opp_score, 112);
  CHECK_EQ(status_text(f, o, ""), std::string("Final | IND 0-0 | MIN 1-0"));
  f.short_detail = "Final/OT";
  CHECK_EQ(status_text(f, o, ""), std::string("Final/OT | IND 0-0 | MIN 1-0"));

  GameSnapshot x;
  CHECK(!parse_event_str(slurp("fixtures/event_nba_live.json"), Sport::BASKETBALL, kBlazers, x));  // not in it
  CHECK(!parse_event_str(slurp("fixtures/event_nba_live.json"), Sport::BASKETBALL, kPacers, x, "401914124"));  // some other event
  CHECK(!parse_event_str("{nope", Sport::BASKETBALL, kPacers, x));
}

static void test_nba_splash() {
  GameSnapshot prev = hoops_event("fixtures/event_nba_live.json", kPacers);
  auto after = [&](int us, int them, GameState st) {
    GameSnapshot c = prev;
    c.team_score += us;
    c.opp_score += them;
    c.state = st;
    c.completed = st == GameState::POST;
    return c;
  };
  // Baskets never splash, whoever scores.
  CHECK_EQ(decide_splash(prev, after(3, 0, GameState::IN), true).text, std::string(""));
  CHECK_EQ(decide_splash(prev, after(0, 2, GameState::IN), true).text, std::string(""));
  CHECK_EQ(decide_splash(prev, after(2, 0, GameState::IN), true, true).text, std::string(""));
  Splash win = decide_splash(prev, after(10, 0, GameState::POST), true);
  CHECK_EQ(win.text, std::string("IND WINS!"));
  CHECK_EQ(win.color, (uint32_t) 0x0c2340);
  CHECK_EQ(decide_splash(prev, after(0, 10, GameState::POST), true).text, std::string(""));
  CHECK_EQ(decide_splash(prev, after(0, 10, GameState::POST), true, true).text, std::string("MIN WINS!"));
  GameSnapshot fin = after(10, 0, GameState::POST);
  CHECK_EQ(decide_splash(fin, fin, true).text, std::string(""));
  // The recorded final after the recorded live poll: IND won 123-112.
  GameSnapshot final_doc = hoops_event("fixtures/event_nba_final.json", kPacers);
  CHECK_EQ(decide_splash(prev, final_doc, true).text, std::string("IND WINS!"));
  CHECK_EQ(decide_splash(hoops_event("fixtures/event_nba_live.json", kWolves),
                         hoops_event("fixtures/event_nba_final.json", kWolves), true)
               .text,
           std::string(""));
}

// Men's college basketball, recorded 2026-10-07 in the off season: last
// season's finals (ESPN serves only the final state of a past game) and the
// coming season's opener (see fixtures/README.md).
static const uint32_t kMichigan = 130, kUConn = 41, kPenn = 219;

static void test_mcbb_urls() {
  CHECK_EQ(team_url(League::MCBB, 130),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/mens-college-basketball/teams/130"));
  CHECK_EQ(event_url(League::MCBB, "401856600"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/mens-college-basketball/scoreboard/401856600"));
  CHECK_EQ(team_logo_url(League::MCBB, 130, "MICH"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/130.png&w=64&h=64"));
  const LeagueInfo *l = league_by_key("mcbb");
  CHECK(l != nullptr && !l->season_list && l->logo_by_id && l->sport == Sport::BASKETBALL);
  CHECK_EQ(std::string(league_path(League::MCBB)), std::string("mens-college-basketball"));
  int n = 0;
  for (size_t i = 0; i < kTeamCount; i++) {
    const Team &t = kTeams[i];
    if (t.league != League::MCBB)
      continue;
    n++;
    if (t.espn_id == kMichigan)
      CHECK_EQ(team_option(t), std::string("NCAAM: Michigan Wolverines"));
  }
  CHECK(n >= 350);
}

static void test_mcbb() {
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_mcbb_mich.json"), s));
  CHECK_EQ(s.event_id, std::string("401925733"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-11-02T23:00Z"));
  CHECK_EQ(s.team_color, std::string("00274c"));

  GameSnapshot p = hoops_event("fixtures/event_mcbb_pre.json", kMichigan);
  CHECK(p.state == GameState::PRE);
  CHECK_EQ((int) p.nba.regulation, 2);
  CHECK_EQ(p.opp_abbr, std::string("OAK"));
  CHECK_EQ(p.team_logo, std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/130.png&w=64&h=64"));
  TickerOptions o;
  CHECK_EQ(status_text(p, o, "Nov 2 6:00 PM"), std::string("Nov 2 6:00 PM | BTN | Crisler Center"));

  // The national championship: two halves, no series.
  GameSnapshot f = hoops_event("fixtures/event_mcbb_final.json", kUConn);
  CHECK(f.state == GameState::POST);
  CHECK_EQ((int) f.nba.regulation, 2);
  CHECK_EQ(f.team_score, 63);
  CHECK_EQ(f.opp_score, 69);
  CHECK_EQ(status_text(f, o, ""), std::string("Final | #2 CONN 34-6 | #1 MICH 37-3"));
  CHECK_EQ(basketball_series(f), std::string(""));

  // Overtime is period 3 after two halves.
  GameSnapshot ot = hoops_event("fixtures/event_mcbb_ot.json", kPenn);
  CHECK_EQ(ot.period, 3);
  CHECK(ot.team_winner);
  CHECK_EQ(status_text(ot, o, "").rfind("Final/OT | PENN ", 0), (size_t) 0);

  // Past games come back final only, so the live clock is checked on a copy.
  GameSnapshot live = f;
  live.state = GameState::IN;
  live.nba.phase = Phase::PLAY;
  live.period = 1;
  live.display_clock = "12:34";
  CHECK_EQ(clock_text(live), std::string("12:34 1st"));
  live.period = 2;
  CHECK_EQ(clock_text(live), std::string("12:34 2nd"));
  live.period = 3;
  CHECK_EQ(clock_text(live), std::string("12:34 OT"));
  live.period = 4;
  CHECK_EQ(clock_text(live), std::string("12:34 2OT"));
  live.nba.phase = Phase::HALFTIME;
  live.period = 1;
  CHECK_EQ(clock_text(live), std::string("Halftime"));
  live.nba.phase = Phase::END_PERIOD;
  live.period = 2;
  CHECK_EQ(clock_text(live), std::string("End 2nd"));
}

// Women's college basketball, recorded 2026-11-06: UConn's team document
// with the season just started, a game scheduled that night, the day's
// full Division I scoreboard and a final from 2026-01-10 (see
// fixtures/README.md). The women's game plays quarters, not halves: the
// documents say so (format.regulation.periods is 4, the men's say 2).
static const uint32_t kUConnW = 41, kTexasTechW = 2641, kNotreDameW = 87;

static void test_wcbb_urls() {
  CHECK_EQ(team_url(League::WCBB, 41),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/womens-college-basketball/teams/41"));
  CHECK_EQ(event_url(League::WCBB, "401919954"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/womens-college-basketball/scoreboard/401919954"));
  CHECK_EQ(team_logo_url(League::WCBB, 41, "CONN"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/41.png&w=64&h=64"));
  const LeagueInfo *l = league_by_key("wcbb");
  CHECK(l != nullptr && !l->season_list && l->logo_by_id && l->sport == Sport::BASKETBALL);
  CHECK_EQ(std::string(league_path(League::WCBB)), std::string("womens-college-basketball"));
  // "All women's college basketball live games", as the device page says it.
  CHECK_EQ(league_live_name(League::WCBB), std::string("women's college basketball"));
  int n = 0;
  for (size_t i = 0; i < kTeamCount; i++) {
    const Team &t = kTeams[i];
    if (t.league != League::WCBB)
      continue;
    n++;
    if (t.espn_id == kUConnW)
      CHECK_EQ(team_option(t), std::string("NCAAW: UConn Huskies"));
  }
  CHECK(n >= 350);
  // Like the men's scan, the women's day scan needs the Division I group,
  // or it sees only the ranked teams' games (2 of 45 on 2026-11-06).
  CHECK_EQ(scan_url(League::WCBB, parse_iso8601_z("2026-02-14T20:00Z")),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/womens-college-basketball/scoreboard"
                       "?groups=50&limit=300&dates=20260214"));
}

static void test_wcbb() {
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_wcbb_uconn.json"), s));
  CHECK_EQ(s.event_id, std::string("401911738"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-11-08T19:00Z"));
  CHECK_EQ(s.team_color, std::string("0c2340"));
  CHECK_EQ(s.group, 4u);
  CHECK_EQ(team_day_url(League::WCBB, s.group, parse_iso8601_z("2026-11-07T01:30Z") - 4 * 3600),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/womens-college-basketball/scoreboard?groups=4&dates=20261106"));

  GameSnapshot p = hoops_event("fixtures/event_wcbb_pre.json", kNotreDameW);
  CHECK(p.state == GameState::PRE);
  CHECK_EQ((int) p.nba.regulation, 4);
  CHECK_EQ(p.opp_abbr, std::string("STO"));
  TickerOptions o;
  CHECK_EQ(status_text(p, o, "Nov 6 7:00 PM"),
           std::string("Nov 6 7:00 PM | #13 ND | ND -45.5 | O/U 146.5 | ACCNX | Hidalgo 32.0 PPG | Paquette 21.0 PPG | Purcell Pavilion"));

  // Texas Tech's 71-60 win at Cincinnati: four quarters, no series.
  GameSnapshot f = hoops_event("fixtures/event_wcbb_final.json", kTexasTechW);
  CHECK(f.state == GameState::POST);
  CHECK_EQ((int) f.nba.regulation, 4);
  CHECK_EQ(f.team_score, 71);
  CHECK_EQ(f.opp_score, 60);
  CHECK_EQ(status_text(f, o, ""), std::string("Final | #17 TTU 18-0 | CIN 6-11"));
  CHECK_EQ(basketball_series(f), std::string(""));

  // The day's Division I scoreboard names Notre Dame's game that night.
  Schedule day;
  CHECK(parse_team_game_str(slurp("fixtures/day_wcbb_20261106.json"), kNotreDameW, day));
  CHECK_EQ(day.event_id, std::string("401919954"));

  // A live copy of the final for the clock: quarters, then overtime.
  GameSnapshot live = f;
  live.state = GameState::IN;
  live.nba.phase = Phase::PLAY;
  live.period = 3;
  live.display_clock = "4:56";
  CHECK_EQ(clock_text(live), std::string("4:56 3rd"));
  live.period = 5;
  CHECK_EQ(clock_text(live), std::string("4:56 OT"));
  live.nba.phase = Phase::HALFTIME;
  live.period = 2;
  CHECK_EQ(clock_text(live), std::string("Halftime"));
}

// A real home run (TB @ NYY, 2026-10-07, Top 6th): ESPN types the play
// "Play Result", so the splash relies on the play text.
static void test_mlb_home_run() {
  const uint32_t kRays = 30, kYankees = 10;
  GameSnapshot before = mlb_event("fixtures/event_mlb_hr_before.json", kRays);
  GameSnapshot after = mlb_event("fixtures/event_mlb_hr.json", kRays);
  CHECK(after.play_id == (int64_t) 4019079871004990057LL);  // ESPN's lastPlay id
  CHECK_EQ(after.mlb.play_type, std::string("Play Result"));
  CHECK(after.last_play.find("homered") != std::string::npos);
  CHECK_EQ(after.team_score - before.team_score, 2);
  CHECK_EQ(decide_splash(before, after, true).text, std::string("HOME RUN!"));
  GameSnapshot nyy_before = mlb_event("fixtures/event_mlb_hr_before.json", kYankees);
  GameSnapshot nyy_after = mlb_event("fixtures/event_mlb_hr.json", kYankees);
  CHECK_EQ(decide_splash(nyy_before, nyy_after, true).text, std::string("TB HOME RUN"));
}

// NHL single-event documents (see fixtures/README.md)
static const uint32_t kJets = 28, kAvalanche = 17, kPenguins = 16, kCapitals = 23, kOilers = 6, kHurricanes = 7;

static GameSnapshot nhl_event(const char *file, uint32_t team) {
  GameSnapshot s;
  std::string json = slurp(file);
  CHECK(parse_event_str(json, Sport::HOCKEY, team, s, root_id(json)));
  return s;
}

static void test_nhl_urls() {
  CHECK_EQ(team_url(League::NHL, 6), std::string("https://site.api.espn.com/apis/site/v2/sports/hockey/nhl/teams/6"));
  CHECK_EQ(event_url(League::NHL, "401891830"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/hockey/nhl/scoreboard/401891830"));
  CHECK_EQ(team_logo_url(League::NHL, 129764, "UTAH"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nhl/500-dark/scoreboard/utah.png&w=64&h=64"));
  CHECK_EQ(std::string(league_key(League::NHL)), std::string("nhl"));
  const LeagueInfo *nhl = league_by_key("nhl");
  CHECK(nhl != nullptr && !nhl->season_list && nhl->linger_min == 30);
  CHECK(league_sport(League::NHL) == Sport::HOCKEY);
  int count = 0;
  for (size_t i = 0; i < kTeamCount; i++) {
    if (kTeams[i].league != League::NHL)
      continue;
    count++;
    if (kTeams[i].espn_id == kPenguins)
      CHECK_EQ(team_option(kTeams[i]), std::string("NHL: Pittsburgh Penguins"));
  }
  CHECK_EQ(count, 32);
}

static void test_nhl_team() {
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_nhl_edm.json"), s));
  CHECK_EQ(s.event_id, std::string("401892456"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-10-08T02:00Z"));
  CHECK_EQ(s.team_color, std::string("00205b"));
  CHECK_EQ(s.team_record, std::string("2-0-1"));  // W-L-OTL
}

// Late in the second intermission: ESPN has moved MIN @ TOR on to the 3rd at
// 20:00 before the puck drops, the last play still "End of 2nd Period". The
// board, Pick the best game, the game leaders and Home Assistant all treat it
// as the intermission it is, until the faceoff (COL @ OTT, the read after
// the puck dropped).
static void test_nhl_late_intermission() {
  const uint32_t kLeafs = 21, kWild = 30;
  GameSnapshot g = nhl_event("fixtures/event_nhl_late_intermission.json", kLeafs);
  CHECK(g.state == GameState::IN);
  CHECK_EQ(g.period, 3);
  CHECK_EQ(g.display_clock, std::string("20:00"));
  CHECK_EQ(g.short_detail, std::string("20:00 - 3rd"));
  CHECK_EQ(g.last_play, std::string("End of 2nd Period"));
  CHECK(hockey_late_intermission(g));
  CHECK_EQ(hockey_intermission_text(g), std::string("End of 2nd"));
  CHECK_EQ(clock_text(g), std::string("End of 2nd"));
  // The ticker: the records, as through the rest of the intermission
  TickerOptions o;
  CHECK_EQ(status_text(g, o, ""), std::string("TOR 8-10-2 | MIN 13-3-4"));
  GameSnapshot w = nhl_event("fixtures/event_nhl_late_intermission.json", kWild);
  CHECK_EQ(status_text(w, o, ""), std::string("MIN 13-3-4 | TOR 8-10-2"));
  GameSnapshot bare = g;
  bare.team_record.clear();
  bare.opp_record.clear();
  CHECK_EQ(status_text(bare, o, ""), std::string("End of 2nd"));
  // The row under the clock is left to the cards, as between periods
  CHECK_EQ(hockey_situation(g, nullptr), std::string(""));
  CHECK(at_break(g));
  CHECK(pick_break(g));
  CHECK(!in_action(g, League::NHL));
  CHECK(leaders_stage(g) == LeadersStage::HALF);
  CHECK(ha_at_break(g));
  CHECK_EQ(ha_periods_over(g), 2);
  CHECK_EQ(ha_period_text(g), std::string("End of 2nd"));
  CHECK_EQ(ha_clock_text(g), std::string(""));

  // The puck dropped: the faceoff is the last play and the clock runs.
  GameSnapshot f = nhl_event("fixtures/event_nhl_faceoff.json", kAvalanche);
  CHECK_EQ(f.period, 3);
  CHECK_EQ(f.display_clock, std::string("19:41"));
  CHECK_EQ(f.last_play, std::string("Ridly Greig faceoff won against Nazem Kadri"));
  CHECK(!hockey_late_intermission(f));
  CHECK_EQ(hockey_intermission_text(f), std::string(""));
  CHECK_EQ(clock_text(f), std::string("19:41 3rd"));
  CHECK(!at_break(f));
  CHECK(leaders_stage(f) == LeadersStage::NONE);
  CHECK(!ha_at_break(f));
  CHECK_EQ(ha_periods_over(f), 2);
  CHECK_EQ(ha_period_text(f), std::string("3rd period"));
  CHECK_EQ(ha_clock_text(f), std::string("19:41"));

  // Play has begun once either changes: the faceoff at 20:00, or a clock
  // that runs while ESPN's last play trails it.
  GameSnapshot t = g;
  t.last_play = f.last_play;
  CHECK(!hockey_late_intermission(t));
  CHECK(!at_break(t));
  CHECK(leaders_stage(t) == LeadersStage::NONE);
  t = g;
  t.display_clock = "19:55";
  t.short_detail = "19:55 - 3rd";
  CHECK(!hockey_late_intermission(t));
  CHECK(!at_break(t));
  CHECK_EQ(clock_text(t), std::string("19:55 3rd"));
  CHECK_EQ(status_text(t, o, ""), std::string("19:55 - 3rd | End of 2nd Period"));
  // The first period has no intermission before it; other sports aren't
  // read this way.
  t = g;
  t.period = 1;
  CHECK(!hockey_late_intermission(t));
  t = g;
  t.sport = Sport::FOOTBALL;
  CHECK(!hockey_late_intermission(t));
  CHECK(!at_break(t));

  // Before overtime: 5 minutes in the regular season, 20 in the playoffs,
  // where the periods after it read "2OT" and on.
  GameSnapshot ot = g;
  ot.period = 4;
  ot.last_play = "End of 3rd Period";
  ot.display_clock = "5:00";
  ot.short_detail = "5:00 - OT";
  CHECK(hockey_late_intermission(ot));
  CHECK_EQ(clock_text(ot), std::string("End of 3rd"));
  CHECK(leaders_stage(ot) == LeadersStage::NONE);
  ot.display_clock = "20:00";
  CHECK(!hockey_late_intermission(ot));
  ot.nhl.playoffs = true;
  CHECK(hockey_late_intermission(ot));
  ot.period = 5;
  ot.last_play = "End of 1st Overtime";
  CHECK_EQ(hockey_intermission_text(ot), std::string("End of OT"));
  ot.period = 6;
  CHECK_EQ(hockey_intermission_text(ot), std::string("End of 2OT"));
  ot.nhl.playoffs = false;
  ot.period = 5;  // the shootout has no clock to wait at
  CHECK(!hockey_late_intermission(ot));

  // Home Assistant: the 2nd ends once, the late part adds nothing, and the
  // 3rd ends after the puck drops and the period is played.
  HaTracker h;
  HaContext c = ha_ctx();
  GameSnapshot r = g;
  r.display_clock = "4:10";
  r.short_detail = "4:10 - 2nd";
  r.last_play = "Shot";
  r.period = 2;
  h.update(r, c);
  r.display_clock = "0:00";
  r.short_detail = "End of 2nd";
  r.last_play = "End of 2nd Period";
  std::vector<HaEvent> e = h.update(r, c);
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].period, 2);
  CHECK(h.update(g, c).empty());
  t = g;
  t.display_clock = "19:41";
  t.short_detail = "19:41 - 3rd";
  t.last_play = f.last_play;
  CHECK(h.update(t, c).empty());
  t.display_clock = "0:00";
  t.short_detail = "End of 3rd";
  t.last_play = "End of 3rd Period";
  e = h.update(t, c);
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].period, 3);
  // A panel that missed "End of 2nd" reports it at the late part, once.
  HaTracker missed;
  r.display_clock = "4:10";
  r.short_detail = "4:10 - 2nd";
  r.last_play = "Shot";
  missed.update(r, c);
  e = missed.update(g, c);
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].period, 2);
  CHECK(missed.update(g, c).empty());
  // A game first seen late in the intermission has the 2nd behind it.
  HaTracker fresh;
  CHECK(fresh.update(g, c).empty());
  e = fresh.update(t, c);
  CHECK_EQ(e.size(), (size_t) 1);
  CHECK_EQ(e[0].period, 3);
}

static void test_nhl_live() {
  // COL @ WPG, 3:21 left in the 1st, a delay of game penalty the last play
  GameSnapshot g = nhl_event("fixtures/event_nhl_live.json", kJets);
  CHECK(g.valid);
  CHECK(g.sport == Sport::HOCKEY);
  CHECK(g.state == GameState::IN);
  CHECK(g.team_home);
  CHECK(!g.nhl.playoffs);
  CHECK_EQ(g.nhl.series, std::string(""));
  CHECK_EQ(g.team_abbr, std::string("WPG"));
  CHECK_EQ(g.opp_abbr, std::string("COL"));
  CHECK_EQ(g.team_score, 0);
  CHECK_EQ(g.opp_score, 0);
  CHECK_EQ(g.period, 1);
  CHECK_EQ(g.possession, 0);
  CHECK_EQ(g.team_timeouts, 0);
  CHECK_EQ(g.down_distance, std::string(""));
  CHECK_EQ(g.team_record, std::string("2-0-1"));
  CHECK_EQ(g.opp_record, std::string("2-0-0"));
  CHECK_EQ(g.team_logo, std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nhl/500-dark/scoreboard/wpg.png&w=64&h=64"));
  CHECK_EQ(clock_text(g), std::string("3:21 1st"));
  const std::string penalty = "Delaying Game - Puck over glass served by Fedor Svechkov";
  CHECK_EQ(g.last_play, penalty);
  TickerOptions o;
  o.clock = false;
  CHECK_EQ(status_text(g, o, ""), penalty);
  TickerOptions with_clock;
  CHECK_EQ(status_text(g, with_clock, ""), "3:21 - 1st | " + penalty);
  TickerOptions quiet = o;
  quiet.last_play = false;
  CHECK_EQ(status_text(g, quiet, ""), std::string("3:21 - 1st"));
  GameSnapshot nameless = g;  // seen live: a goal before ESPN had the scorer
  nameless.last_play = ", assists: Neal Pionk (1), Dylan Samberg (1)";
  CHECK_EQ(status_text(nameless, o, ""), std::string("assists: Neal Pionk (1), Dylan Samberg (1)"));

  // The same game from the visitors' side
  GameSnapshot c = nhl_event("fixtures/event_nhl_live.json", kAvalanche);
  CHECK(!c.team_home);
  CHECK_EQ(c.team_abbr, std::string("COL"));
  CHECK_EQ(c.team_record, std::string("2-0-0"));

  // Intermission: PIT @ WSH after the 1st, the ticker shows the records
  GameSnapshot e = nhl_event("fixtures/event_nhl_end.json", kPenguins);
  CHECK(e.state == GameState::IN);
  CHECK(!e.team_home);
  CHECK_EQ(e.team_score, 1);
  CHECK_EQ(e.opp_score, 2);
  CHECK_EQ(clock_text(e), std::string("End of 1st"));
  CHECK_EQ(status_text(e, o, ""), std::string("PIT 2-1-0 | WSH 1-1-0"));
  CHECK_EQ(status_text(e, quiet, ""), std::string("PIT 2-1-0 | WSH 1-1-0"));
  GameSnapshot w = nhl_event("fixtures/event_nhl_end.json", kCapitals);
  CHECK_EQ(w.team_score, 2);
  CHECK_EQ(status_text(w, o, ""), std::string("WSH 1-1-0 | PIT 2-1-0"));

  // Overtime, then the shootout (regular season) or more overtime (playoffs)
  GameSnapshot ot = g;
  ot.period = 4;
  ot.display_clock = "3:10";
  ot.short_detail = "3:10 - OT";
  CHECK_EQ(clock_text(ot), std::string("3:10 OT"));
  ot.display_clock = "0:00";
  ot.short_detail = "End of OT";
  CHECK_EQ(clock_text(ot), std::string("End of OT"));
  GameSnapshot so = ot;
  so.period = 5;
  so.short_detail = "Shootout";
  CHECK_EQ(clock_text(so), std::string("SO"));
  so.short_detail = "0:00 - SO";
  CHECK_EQ(clock_text(so), std::string("SO"));
  GameSnapshot ot2 = so;
  ot2.nhl.playoffs = true;
  ot2.display_clock = "12:00";
  ot2.short_detail = "12:00 - 2OT";
  CHECK_EQ(clock_text(ot2), std::string("12:00 2OT"));
  ot2.period = 6;
  CHECK_EQ(clock_text(ot2), std::string("12:00 3OT"));
}

// The pre-game ticker's week, forecast and leaders, and what keeps them out.
static void test_pregame_extras() {
  // RUTG at NU on 2026-10-24: ESPN sent "33" as the forecast's words and
  // "Clear" as its condition id
  GameSnapshot nu;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_pre_weather.json"), Sport::FOOTBALL, 77, nu, "401858498"));
  CHECK(nu.state == GameState::PRE);
  CHECK_EQ((int) nu.week, 8);
  CHECK_EQ(nu.weather, std::string("54F Clear"));
  CHECK_EQ(nu.team_leader, std::string("Chiles 1,398 yds 9 TD"));
  CHECK_EQ(nu.opp_leader, std::string("Lonergan 1,066 yds 10 TD"));
  // NU was #24 that week; RUTG unranked (ESPN sends 99)
  CHECK_EQ((int) nu.team_rank, 24);
  CHECK_EQ((int) nu.opp_rank, 99);
  TickerOptions o;
  o.odds = false;
  CHECK_EQ(status_text(nu, o, "Sat 2:30 PM"),
           std::string("Week 8 | Sat 2:30 PM | #24 NU | Chiles 1,398 yds 9 TD | Lonergan 1,066 yds 10 TD | 54F Clear at Ryan Field"));
  // A named game leads instead of the week, and a venue that repeats the
  // name leaves the forecast on its own
  GameSnapshot bowl = nu;
  bowl.game_name = bowl.venue = "Rose Bowl";
  CHECK_EQ(espn::detail::pregame_name(bowl), std::string("Rose Bowl"));
  CHECK_EQ(espn::detail::venue_line(bowl), std::string("54F Clear"));
  bowl.weather.clear();
  CHECK_EQ(espn::detail::venue_line(bowl), std::string(""));
  // A dome's forecast is left out (ATL's indoor stadium, "Sunny" in the feed)
  GameSnapshot atl;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_pre.json"), Sport::FOOTBALL, 1, atl));
  CHECK_EQ(atl.weather, std::string(""));
  CHECK_EQ((int) atl.week, 6);
  // Once the game is on: no week, forecast or leaders
  GameSnapshot live;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_live.json"), Sport::FOOTBALL, 2229, live, "401871053"));
  CHECK_EQ((int) live.week, 0);
  CHECK_EQ(live.weather, std::string(""));
  GameSnapshot top = mlb_event("fixtures/event_mlb_top.json", kBraves);
  CHECK_EQ(top.team_leader, std::string(""));
  CHECK_EQ(top.opp_leader, std::string(""));
  // A postseason game has no week
  CHECK_EQ((int) mlb_event("fixtures/event_mlb_pre.json", kBrewers).week, 0);

  // The board's kickoff forecast (weather.h): ESPN's temperature as a number
  // and AccuWeather's icon number from whichever field has no letters, and
  // for a forecast of the panel's own, the venue's place and whether it is
  // indoors.
  CHECK_EQ((int) nu.weather_f, 54);
  CHECK_EQ((int) nu.weather_accu, 33);  // in displayValue that day
  CHECK_EQ(nu.venue_place, std::string("Evanston, IL"));
  CHECK_EQ((int) nu.venue_indoor, 0);
  CHECK_EQ((int) atl.venue_indoor, 1);
  CHECK_EQ((int) atl.weather_f, (int) kNoWeatherF);
  CHECK_EQ(atl.venue_place, std::string(""));  // a dome needs no forecast
  GameSnapshot sd = mlb_event("fixtures/event_mlb_pre.json", kBrewers);
  CHECK_EQ(sd.venue_place, std::string("San Diego, California"));
  CHECK_EQ((int) sd.weather_f, 82);
  CHECK_EQ((int) sd.weather_accu, 34);  // in conditionId
  // Soccer: no forecast from ESPN and no indoor flag; MLS writes the state in
  // the city.
  GameSnapshot ars;
  CHECK(parse_event_str(slurp("fixtures/event_epl_pre.json"), Sport::SOCCER, 359, ars));
  CHECK_EQ(ars.venue_place, std::string("London, England"));
  CHECK_EQ((int) ars.venue_indoor, -1);
  CHECK_EQ((int) ars.weather_f, (int) kNoWeatherF);
  CHECK_EQ(espn::detail::venue_place("Miami, Florida", "", "USA"), std::string("Miami, Florida"));
  CHECK_EQ(espn::detail::venue_place("", "TX", "USA"), std::string(""));
  CHECK_EQ(espn::detail::venue_place("Foxborough", "", ""), std::string("Foxborough"));
  // An indoor sport reads no address
  GameSnapshot nba;
  CHECK(parse_event_str(slurp("fixtures/event_nba_pre.json"), Sport::BASKETBALL, 22, nba));
  CHECK(nba.state == GameState::PRE);
  CHECK_EQ(nba.venue_place, std::string(""));
  CHECK_EQ(live.venue_place, std::string(""));  // only before the start
  // The ticker's forecast follows the panel when it says one: Celsius, or its
  // own forecast for a game ESPN has none for
  o.weather = "12C Clear";
  CHECK_EQ(espn::detail::venue_line(nu, o), std::string("12C Clear at Ryan Field"));
  o.weather.clear();
  CHECK_EQ(espn::detail::venue_line(nu, o), std::string("54F Clear at Ryan Field"));

  CHECK_EQ(espn::detail::stat_leader("G. Antetokounmpo", "35.0", "PPG"), std::string("Antetokounmpo 35.0 PPG"));
  CHECK_EQ(espn::detail::stat_leader("M. Penix Jr.", "3", "pts"), std::string("Penix Jr. 3 pts"));
  CHECK_EQ(espn::detail::stat_leader("C. McDavid", "0", "pts"), std::string(""));
  CHECK_EQ(espn::detail::stat_leader("C. McDavid", "0.0", "PPG"), std::string(""));
  CHECK_EQ(espn::detail::stat_leader("C. McDavid", "--", "pts"), std::string(""));
  CHECK_EQ(espn::detail::stat_leader("C. McDavid", "1.2.3", "PPG"), std::string(""));
  CHECK_EQ(espn::detail::stat_leader("C. McDavid", "", "pts"), std::string(""));
  CHECK_EQ(espn::detail::stat_leader("", "9", "pts"), std::string(""));

  // The forecast's words and temperature, and what makes them unusable
  auto wx = [](const char *json) {
    JsonDocument d;
    deserializeJson(d, json);
    return espn::detail::weather_text(d.as<JsonObjectConst>());
  };
  CHECK_EQ(wx(R"({"temperature":76,"displayValue":"Cloudy","conditionId":"7"})"), std::string("76F Cloudy"));
  CHECK_EQ(wx(R"({"temperature":-4,"displayValue":"Snow","conditionId":"22"})"), std::string("-4F Snow"));
  // The state sends the words, so a control character in them is a space
  CHECK_EQ(wx(R"({"temperature":54,"displayValue":"Mostly\u000bclear","conditionId":"34"})"), std::string("54F Mostly clear"));
  CHECK_EQ(wx(R"({"temperature":71.6,"displayValue":"7","conditionId":"7"})"), std::string("72F"));
  CHECK_EQ(wx(R"({"temperature":"hot","displayValue":"Sunny"})"), std::string(""));
  CHECK_EQ(wx(R"({"displayValue":"Sunny"})"), std::string(""));
  CHECK_EQ(wx(R"({"temperature":400,"displayValue":"Sunny"})"), std::string(""));
  CHECK_EQ(wx(R"({"temperature":80,"displayValue":"Mostly sunny with a chance of afternoon thunderstorms"})"),
           std::string("80F Mostly sunny with a chance of"));
}

static void test_nhl_pre_post() {
  GameSnapshot p = nhl_event("fixtures/event_nhl_pre.json", kOilers);
  CHECK(p.state == GameState::PRE);
  CHECK(!p.team_home);
  CHECK_EQ(p.odds, std::string("EDM -135"));
  CHECK_EQ(p.over_under, std::string("6.5"));
  CHECK_EQ(p.tv, std::string("ESPN+"));
  TickerOptions o;
  CHECK_EQ(status_text(p, o, "Today 10:00 PM"),
           std::string("Today 10:00 PM | EDM -135 | O/U 6.5 | ESPN+ | McDavid 9 pts | Carlsson 5 pts | Honda Center"));
  TickerOptions no_odds;
  no_odds.odds = false;
  CHECK_EQ(status_text(p, no_odds, ""), std::string("10/7 - 10:00 PM EDT | McDavid 9 pts | Carlsson 5 pts | Honda Center"));
  TickerOptions narrow = no_odds;
  narrow.records = true;
  narrow.leaders = false;
  CHECK_EQ(status_text(p, narrow, ""), std::string("10/7 - 10:00 PM EDT | EDM 2-0-1, ANA 2-0-0 | Honda Center"));

  // Tonight's final, and the win splash from the intermission document of the same game
  GameSnapshot f = nhl_event("fixtures/event_nhl_final.json", kCapitals);
  CHECK(f.state == GameState::POST);
  CHECK(f.team_winner);
  CHECK_EQ(f.team_score, 5);
  CHECK_EQ(f.opp_score, 3);
  CHECK_EQ(status_text(f, o, ""), std::string("Final | WSH 2-1-0 | PIT 2-2-0"));
  GameSnapshot w = nhl_event("fixtures/event_nhl_end.json", kCapitals);
  CHECK_EQ(decide_splash(w, f, true).text, std::string("WSH WINS!"));
  CHECK_EQ(decide_splash(w, f, true).color, (uint32_t) 0xd71830);
  GameSnapshot lost_prev = nhl_event("fixtures/event_nhl_end.json", kPenguins);
  GameSnapshot lost = nhl_event("fixtures/event_nhl_final.json", kPenguins);
  CHECK_EQ(decide_splash(lost_prev, lost, true).text, std::string(""));
  CHECK_EQ(decide_splash(lost_prev, lost, true, true).text, std::string("WSH WINS!"));

  // A regular-season shootout: CAR won it 5-4
  GameSnapshot so = nhl_event("fixtures/event_nhl_final_so.json", kPenguins);
  CHECK(so.state == GameState::POST);
  CHECK(!so.team_winner);
  CHECK_EQ(so.period, 5);
  CHECK_EQ(so.team_score, 4);
  CHECK_EQ(so.opp_score, 5);
  CHECK_EQ(clock_text(so), std::string("Final/SO"));
  CHECK_EQ(status_text(so, o, ""), std::string("Final/SO | PIT 32-17-15 | CAR 41-17-6"));

  // A playoff game in double overtime: the series line stands in for records
  GameSnapshot po = nhl_event("fixtures/event_nhl_final_2ot.json", kHurricanes);
  CHECK(po.nhl.playoffs);
  CHECK(po.team_winner);
  CHECK_EQ(po.nhl.series, std::string("CAR leads series 2-0"));
  CHECK_EQ(status_text(po, o, ""), std::string("Final/2OT | CAR leads series 2-0"));
  // ESPN's regular season series ("Season series tied 1-1") leaves the records in place.
  {
    std::string reg = slurp("fixtures/event_nhl_final_2ot.json");
    const std::pair<std::string, std::string> swaps[] = {
        {"\"season\":{\"year\":2026,\"type\":3}", "\"season\":{\"year\":2026,\"type\":2}"},
        {"\"type\":\"playoff\"", "\"type\":\"season\""}};
    for (const auto &sw : swaps) {
      size_t at = reg.find(sw.first);
      CHECK(at != std::string::npos);
      if (at != std::string::npos)
        reg.replace(at, sw.first.size(), sw.second);
    }
    GameSnapshot rs;
    CHECK(parse_event_str(reg, Sport::HOCKEY, kHurricanes, rs, root_id(reg)));
    CHECK(!rs.nhl.playoffs);
    CHECK_EQ(rs.nhl.series, std::string(""));
  }
  GameSnapshot pre = po;
  pre.state = GameState::PRE;
  pre.odds = pre.over_under = pre.tv = "";
  CHECK_EQ(status_text(pre, o, "Today 7:00 PM"),
           std::string("East 1st Round - Game 2 | Today 7:00 PM | CAR leads series 2-0 | Lenovo Center"));

  GameSnapshot x;
  CHECK(!parse_event_str(slurp("fixtures/event_nhl_live.json"), Sport::HOCKEY, kPenguins, x));  // not in it
  CHECK(!parse_event_str(slurp("fixtures/event_nhl_live.json"), Sport::HOCKEY, kJets, x, "401892456"));  // some other event
  CHECK(!parse_event_str("{nope", Sport::HOCKEY, kJets, x));
}

// One edit to a fixture's text, checked to apply
static std::string swapped(std::string json, const std::string &from, const std::string &to) {
  size_t at = json.find(from);
  CHECK(at != std::string::npos);
  if (at != std::string::npos)
    json.replace(at, from.size(), to);
  return json;
}

// Hockey's row under the clock on a 128-wide board: shots on goal and the
// latest goal, held from read to read.
static void test_nhl_row() {
  // Shots are the other goalie's saves plus the side's goals: COL @ WPG,
  // WPG's goalie 16 saves, COL's 6, no goals yet.
  GoalHolds holds;
  auto row = [&holds](const GameSnapshot &s, size_t max = 25) {
    return hockey_situation(s, holds.find(s.event_id), max);
  };
  GameSnapshot g = nhl_event("fixtures/event_nhl_live.json", kJets);
  CHECK_EQ((int) g.nhl.team_shots, 6);
  CHECK_EQ((int) g.nhl.opp_shots, 16);
  CHECK_EQ((int) g.nhl.goal_score, 0);  // the last play is a penalty
  CHECK_EQ(row(g), std::string("Shots on goal 6-16"));
  GameSnapshot c = nhl_event("fixtures/event_nhl_live.json", kAvalanche);
  CHECK_EQ(row(c), std::string("Shots on goal 16-6"));  // ours first, as the scores
  // Between periods the row is the line score's and the leaders' (PIT 4
  // shots, WSH 14 after the 1st: ESPN's .750 and .857 save percentages agree)
  GameSnapshot e = nhl_event("fixtures/event_nhl_end.json", kPenguins);
  CHECK_EQ((int) e.nhl.team_shots, 4);
  CHECK_EQ((int) e.nhl.opp_shots, 14);
  CHECK_EQ(row(e), std::string(""));
  // After the final, nothing
  GameSnapshot f = nhl_event("fixtures/event_nhl_final.json", kCapitals);
  CHECK_EQ((int) f.nhl.team_shots, 27);
  CHECK_EQ((int) f.nhl.opp_shots, 30);
  CHECK_EQ(row(f), std::string(""));
  // A shootout's attempts stay out: ESPN's goals stat has CAR on 4 though
  // its score says 5 (PIT 28 shots, CAR 44: .857 and .909)
  GameSnapshot so = nhl_event("fixtures/event_nhl_final_so.json", kPenguins);
  CHECK_EQ((int) so.nhl.team_shots, 28);
  CHECK_EQ((int) so.nhl.opp_shots, 44);
  GameSnapshot ot2 = nhl_event("fixtures/event_nhl_final_2ot.json", kHurricanes);
  CHECK_EQ((int) ot2.nhl.team_shots, 49);
  CHECK_EQ((int) ot2.nhl.opp_shots, 39);
  // No stats in the document: no shots line
  {
    std::string bare = swapped(slurp("fixtures/event_nhl_live.json"), "\"name\":\"saves\"", "\"name\":\"x\"");
    GameSnapshot b;
    CHECK(parse_event_str(bare, Sport::HOCKEY, kJets, b, root_id(bare)));
    CHECK_EQ((int) b.nhl.opp_shots, -1);
    CHECK_EQ(row(b), std::string(""));
  }

  // A goal: COL scores at 3:21 of the 1st. ESPN's text names the scorer
  // first; athletesInvolved, when it comes, wins.
  const std::string penalty =
      R"j({"id":"401892455000004540","type":{"text":"Delaying Game - Puck over Glass"},"text":"Delaying Game - Puck over glass served by Fedor Svechkov","scoreValue":0,"team":{"id":"17"}})j";
  const std::string goal =
      R"j({"id":"401892455000004600","type":{"id":"505","text":"Goal"},"text":"Nathan MacKinnon (4) Wrist Shot, assists: Cale Makar (6)","scoreValue":1,"team":{"id":"17"}})j";
  std::string doc = slurp("fixtures/event_nhl_live.json");
  // WPG is listed first, so COL's is the second score
  size_t first = doc.find("\"score\":\"0\"");
  size_t second = doc.find("\"score\":\"0\"", first + 1);
  CHECK(second != std::string::npos);
  if (second != std::string::npos)
    doc.replace(second, 11, "\"score\":\"1\"");
  std::string scored = swapped(doc, penalty, goal);
  GameSnapshot gl;
  CHECK(parse_event_str(scored, Sport::HOCKEY, kJets, gl, root_id(scored)));
  CHECK_EQ(gl.opp_score, 1);
  CHECK_EQ((int) gl.nhl.goal_score, 1);
  CHECK_EQ((int) gl.nhl.goal_period, 1);
  CHECK_EQ(std::string(gl.nhl.goal_clock), std::string("3:21"));
  CHECK_EQ(std::string(gl.nhl.goal_name), std::string("MacKinnon"));
  CHECK(holds.find(gl.event_id) == nullptr);
  holds.update(gl);
  CHECK(holds.find(gl.event_id) != nullptr);
  // With a goal on one line the shots go short, and the goal keeps what fits
  CHECK_EQ(row(gl), std::string("Shots 6-16  MacKinnon"));
  {
    // The rotation's two lines, each longest form first
    std::string s[3], l[3];
    hockey_row_forms(gl, holds.find(gl.event_id), s, l);
    CHECK_EQ(s[0], std::string("Shots on goal 6-16"));
    CHECK_EQ(s[1], std::string("Shots 6-16"));
    CHECK_EQ(s[2], std::string("SOG 6-16"));
    CHECK_EQ(l[0], std::string("1st 3:21 MacKinnon"));
    CHECK_EQ(l[1], std::string("3:21 MacKinnon"));  // the goal's own period: the clock row says it
    CHECK_EQ(l[2], std::string("MacKinnon"));
    hockey_row_forms(e, holds.find(e.event_id), s, l);  // between periods: nothing
    CHECK_EQ(s[0] + l[0], std::string(""));
  }
  {
    std::string named = swapped(scored, R"j("scoreValue":1,)j",
                                R"j("scoreValue":1,"athletesInvolved":[{"shortName":"N. MacKinnon"}],)j");
    GameSnapshot n;
    CHECK(parse_event_str(named, Sport::HOCKEY, kJets, n, root_id(named)));
    CHECK_EQ(std::string(n.nhl.goal_name), std::string("MacKinnon"));
  }
  // Seen live: the goal before ESPN had its scorer
  {
    std::string nameless = swapped(scored, "Nathan MacKinnon (4) Wrist Shot, assists: Cale Makar (6)",
                                   ", assists: Cale Makar (6)");
    GameSnapshot n;
    CHECK(parse_event_str(nameless, Sport::HOCKEY, kJets, n, root_id(nameless)));
    CHECK_EQ(std::string(n.nhl.goal_name), std::string(""));
    GoalHolds h2;
    h2.update(n);
    CHECK_EQ(hockey_situation(n, h2.find(n.event_id)), std::string("Shots 6-16  1st 3:21 Goal"));
    // The next read names him, and keeps the first read's clock
    GameSnapshot later = gl;
    later.display_clock = "2:58";
    snprintf(later.nhl.goal_clock, sizeof(later.nhl.goal_clock), "%s", "2:58");
    h2.update(later);
    CHECK_EQ(std::string(h2.find(n.event_id)->clock), std::string("3:21"));
    CHECK_EQ(std::string(h2.find(n.event_id)->name), std::string("MacKinnon"));
  }

  // Held: the next play is a penalty, and the row keeps the goal
  GameSnapshot next = g;  // the penalty document, with COL's goal on the score
  next.opp_score = 1;
  next.display_clock = "1:10";
  holds.update(next);
  CHECK_EQ(row(next), std::string("Shots 6-16  MacKinnon"));
  // ...even when the board's snapshot starts over (a reread, or Live games
  // switching away and back): the hold is kept apart from it
  GameSnapshot reread = next;
  CHECK_EQ(row(reread), std::string("Shots 6-16  MacKinnon"));
  // Into the 2nd: the period stays with the goal, the clock gives way
  GameSnapshot p2 = next;
  p2.period = 2;
  p2.display_clock = "18:40";
  p2.short_detail = "18:40 - 2nd";
  holds.update(p2);
  CHECK_EQ(row(p2), std::string("Shots 6-16  1st MacKinnon"));
  p2.nhl.team_shots = 21;
  p2.nhl.opp_shots = 19;
  CHECK_EQ(row(p2), std::string("Shots 21-19  MacKinnon"));

  // Fitting the room, on a goal of this period
  GoalHold k;
  k.event = 1;
  k.score = 2;
  k.period = 2;
  snprintf(k.clock, sizeof(k.clock), "%s", "12:04");
  snprintf(k.name, sizeof(k.name), "%s", "Kane");
  CHECK_EQ(hockey_situation(p2, &k), std::string("Shots 21-19  12:04 Kane"));
  snprintf(k.name, sizeof(k.name), "%s", "Ekman-Larsson");
  CHECK_EQ(hockey_situation(p2, &k), std::string("Shots on goal 21-19"));  // no room for the goal: the shots stay
  snprintf(k.name, sizeof(k.name), "%s", "Kane");
  CHECK_EQ(hockey_situation(p2, &k, 12), std::string("Shots 21-19"));
  GameSnapshot nostats = p2;
  nostats.nhl.team_shots = -1;
  CHECK_EQ(hockey_situation(nostats, &k), std::string("2nd 12:04 Kane"));
  CHECK_EQ(hockey_situation(nostats, &k, 10), std::string("12:04 Kane"));
  CHECK_EQ(hockey_situation(p2, nullptr), std::string("Shots on goal 21-19"));
  GameSnapshot big = p2;
  big.nhl.team_shots = 104;
  big.nhl.opp_shots = 100;
  CHECK_EQ(hockey_situation(big, nullptr, 20), std::string("Shots 104-100"));  // too wide spelled out

  // A newer goal replaces the held one
  GameSnapshot tie = gl;
  tie.team_score = 1;
  tie.nhl.goal_score = 2;
  snprintf(tie.nhl.goal_name, sizeof(tie.nhl.goal_name), "%s", "Connor");
  snprintf(tie.nhl.goal_clock, sizeof(tie.nhl.goal_clock), "%s", "0:45");
  holds.update(tie);
  CHECK_EQ(std::string(holds.find(tie.event_id)->name), std::string("Connor"));
  CHECK_EQ(std::string(holds.find(tie.event_id)->clock), std::string("0:45"));
  // A goal taken back on review: the score falls below it and it drops
  holds.update(gl);   // the 1-0 goal again: a goal of its own
  holds.update(g);    // 0-0 on the scoreboard
  CHECK(holds.find(g.event_id) == nullptr);
  CHECK_EQ(row(g), std::string("Shots on goal 6-16"));
  // Each game keeps its own, four at a time, the oldest going first
  GoalHolds four;
  for (int i = 0; i < 5; i++) {
    GameSnapshot x = gl;
    x.event_id = std::to_string(401892460 + i);
    four.update(x);
  }
  CHECK(four.find("401892460") == nullptr);
  for (int i = 1; i < 5; i++)
    CHECK(four.find(std::to_string(401892460 + i)) != nullptr);
  CHECK(four.find("") == nullptr);
  // Another sport, or a read without a goal for a game it never held: nothing
  GameSnapshot nba = gl;
  nba.sport = Sport::BASKETBALL;
  nba.event_id = "401892499";
  four.update(nba);
  CHECK(four.find("401892499") == nullptr);
  GameSnapshot quiet = g;
  quiet.event_id = "401892498";
  four.update(quiet);
  CHECK(four.find("401892498") == nullptr);

  // A real goal read, FLA @ BOS on 11/8: Geekie's slap shot, ESPN's clock
  // already at 3:55. BOS 10 shots (FLA's 7 saves, .700, and 3 goals), FLA 13.
  const uint32_t kBruins = 1;
  GameSnapshot gk = nhl_event("fixtures/event_nhl_goal.json", kBruins);
  CHECK_EQ((int) gk.nhl.team_shots, 10);
  CHECK_EQ((int) gk.nhl.opp_shots, 13);
  CHECK_EQ((int) gk.nhl.goal_score, 3);
  CHECK_EQ((int) gk.nhl.goal_period, 1);
  CHECK_EQ(std::string(gk.nhl.goal_clock), std::string("3:55"));
  CHECK_EQ(std::string(gk.nhl.goal_name), std::string("Geekie"));  // athletesInvolved's "M. Geekie"
  {
    // Without athletesInvolved, the name from the text: "Morgan Geekie Goal (5) Slap Shot, ..."
    std::string json = swapped(slurp("fixtures/event_nhl_goal.json"), "\"shortName\":\"M. Geekie\"", "\"shortName\":\"\"");
    GameSnapshot t;
    CHECK(parse_event_str(json, Sport::HOCKEY, kBruins, t, root_id(json)));
    CHECK_EQ(std::string(t.nhl.goal_name), std::string("Geekie"));
  }
  GoalHolds hk;
  hk.update(gk);
  CHECK_EQ(hockey_situation(gk, hk.find(gk.event_id)), std::string("Shots 10-13  3:55 Geekie"));
  // A goal the board never saw as a last play (seen live: one under video
  // review): the score moves on, and the older goal comes off the row
  GameSnapshot after = gk;
  after.team_score = 4;
  after.nhl.goal_score = 0;
  hk.update(after);
  CHECK(hk.find(gk.event_id) == nullptr);
  CHECK_EQ(hockey_situation(after, hk.find(after.event_id)), std::string("Shots on goal 10-13"));

  // A shootout's goals don't move the held one
  {
    // The event's own status is the document's last one (the competition's comes first)
    std::string shoot = scored;
    size_t at = shoot.rfind("\"period\":1,");
    CHECK(at != std::string::npos);
    if (at != std::string::npos)
      shoot.replace(at, 11, "\"period\":5,");
    GameSnapshot sh;
    CHECK(parse_event_str(shoot, Sport::HOCKEY, kJets, sh, root_id(shoot)));
    CHECK_EQ((int) sh.nhl.goal_score, 0);
  }
}

static void test_nhl_splash() {
  GameSnapshot prev = nhl_event("fixtures/event_nhl_live.json", kJets);
  auto after = [&](int us, int them) {
    GameSnapshot c = prev;
    c.team_score += us;
    c.opp_score += them;
    return c;
  };
  CHECK_EQ(decide_splash(prev, after(1, 0), true).text, std::string("GOAL!"));
  CHECK_EQ(decide_splash(prev, after(1, 0), false).color, (uint32_t) 0x002d62);
  CHECK_EQ(decide_splash(prev, after(0, 1), true).text, std::string("COL GOAL"));
  CHECK_EQ(decide_splash(prev, after(0, 1), true).color, (uint32_t) 0x860038);
  CHECK_EQ(decide_splash(prev, after(0, 1), false).text, std::string(""));
  CHECK_EQ(decide_splash(prev, after(0, 0), true).text, std::string(""));
  CHECK_EQ(decide_splash(after(1, 0), prev, true).text, std::string(""));  // goal taken back on review
  // Live modes: neither side is ours
  CHECK_EQ(decide_splash(prev, after(1, 0), true, true).text, std::string("WPG GOAL"));
  CHECK_EQ(decide_splash(prev, after(0, 1), true, true).text, std::string("COL GOAL"));
  // The win, including a shootout decided between two polls
  GameSnapshot fin = after(1, 0);
  fin.state = GameState::POST;
  fin.completed = true;
  CHECK_EQ(decide_splash(prev, fin, true).text, std::string("WPG WINS!"));
  GameSnapshot lost = after(0, 1);
  lost.state = GameState::POST;
  lost.completed = true;
  CHECK_EQ(decide_splash(prev, lost, true).text, std::string(""));
  CHECK_EQ(decide_splash(prev, lost, true, true).text, std::string("COL WINS!"));
  GameSnapshot other = after(1, 0);
  other.event_id = "1";
  CHECK_EQ(decide_splash(prev, other, true).text, std::string(""));
  GameSnapshot pre = prev;
  pre.state = GameState::PRE;
  CHECK_EQ(decide_splash(pre, after(1, 0), true).text, std::string(""));
}

// ESPN's team endpoint keeps naming a finished game for hours (PIT's still
// named the 10/7 final at 11 AM Eastern on 10/8). Leagues without a season
// list find the next game in the coming days' scoreboards.
static void test_lookahead() {
  Schedule pit;
  CHECK(parse_team_str(slurp("fixtures/team_nhl_pit_post.json"), pit));
  CHECK_EQ(pit.event_id, std::string("401891830"));
  CHECK(pit.next_final);
  Schedule atl;
  CHECK(parse_team_str(slurp("fixtures/team_mlb_atl.json"), atl));
  CHECK(!atl.next_final);  // its next event was in progress
  Schedule dal;
  CHECK(parse_team_str(slurp("fixtures/team_nfl_dal.json"), dal));
  CHECK(!dal.next_final);

  Schedule next;
  CHECK(parse_team_game_str(slurp("fixtures/day_nhl_20261009.json"), 16, next));
  CHECK_EQ(next.event_id, std::string("401892467"));  // PIT @ CBJ
  CHECK_EQ(next.kickoff_epoch, parse_iso8601_z("2026-10-09T23:00Z"));
  Schedule none;
  CHECK(!parse_team_game_str(slurp("fixtures/day_nhl_20261009.json"), 17, none));  // COL is off
  CHECK(!parse_team_game_str(slurp("fixtures/day_mlb_20261009.json"), 15, none));   // no games at all
  // Game 2 of a doubleheader, after game 1's final.
  const char *dh = R"({"events":[
    {"id":"1","date":"2026-07-04T17:05Z","status":{"type":{"state":"post"}},
     "competitions":[{"competitors":[{"id":"15"},{"id":"19"}]}]},
    {"id":"2","date":"2026-07-04T22:10Z","status":{"type":{"state":"pre"}},
     "competitions":[{"competitors":[{"id":"19"},{"id":"15"}]}]}]})";
  CHECK(parse_team_game_str(dh, 15, next));
  CHECK_EQ(next.event_id, std::string("2"));
  // The scoreboard can still call game 1 live after the panel saw it end.
  const char *dh_live = R"({"events":[
    {"id":"1","date":"2026-07-04T17:05Z","status":{"type":{"state":"in"}},
     "competitions":[{"competitors":[{"id":"15"},{"id":"19"}]}]},
    {"id":"2","date":"2026-07-04T22:10Z","status":{"type":{"state":"pre"}},
     "competitions":[{"competitors":[{"id":"19"},{"id":"15"}]}]}]})";
  CHECK(parse_team_game_str(dh_live, 15, next, "1"));
  CHECK_EQ(next.event_id, std::string("2"));
  CHECK(!parse_team_game_str(slurp("fixtures/day_nhl_20261009.json"), 16, none, "401892467"));
  // A document that does not parse is a failed read, not an off day.
  std::string bad = "{\"events\":[";
  CHECK_EQ(parse_team_game(bad, 16, std::string(), none), -1);
  std::string off = slurp("fixtures/day_mlb_20261009.json");
  CHECK_EQ(parse_team_game(off, 15, std::string(), none), 0);

  // Mid-game, the team endpoint already names the next game; today's
  // scoreboard still has the one on now (LAD @ MIL, Bot 3rd, 2026-10-12).
  Schedule mil;
  CHECK(parse_team_str(slurp("fixtures/team_mlb_mil_live.json"), mil));
  CHECK_EQ(mil.event_id, std::string("401908032"));  // MIL @ LAD, 10/14
  Schedule playing;
  CHECK(parse_team_game_str(slurp("fixtures/day_mlb_20261012.json"), 8, playing));
  CHECK_EQ(playing.event_id, std::string("401908031"));
  CHECK(today_game_first(mil, playing));
  // CLE's game tonight hasn't started: both name it, nothing changes.
  Schedule cle, cle_today;
  cle.event_id = "401908023";
  cle.kickoff_epoch = parse_iso8601_z("2026-10-13T00:00Z");
  CHECK(parse_team_game_str(slurp("fixtures/day_mlb_20261012.json"), 5, cle_today));
  CHECK(!today_game_first(cle, cle_today));
  // No game today, or no next game named at all.
  CHECK(!today_game_first(mil, Schedule{}));
  Schedule unnamed;
  CHECK(today_game_first(unnamed, playing));
  // Doubleheader: game 1 on now, the team endpoint names game 2.
  Schedule game2;
  game2.event_id = "2";
  game2.kickoff_epoch = parse_iso8601_z("2026-07-04T22:10Z");
  CHECK(parse_team_game_str(dh_live, 15, next));
  CHECK(today_game_first(game2, next));

  // The team read takes the game on now from today's scoreboard
  // (take_today_game), and a day read that fails or comes back cut short
  // fails the team read, so the board keeps the game it had instead of
  // jumping to the next one for the rest of this game.
  {
    std::string day = slurp("fixtures/day_mlb_20261012.json");
    Schedule team = mil, today;
    team.opp_id = 119;
    team.opp_abbr = "LAD";
    CHECK_EQ(parse_team_game(day, 8, std::string(), today), 1);
    CHECK(take_today_game(team, 1, today));
    CHECK_EQ(team.event_id, std::string("401908031"));  // LAD @ MIL, on now
    CHECK_EQ(team.opp_id, 0u);
    CHECK(team.opp_abbr.empty());
    for (size_t cut : {day.size() * 9 / 10, day.size() / 2, (size_t) 200}) {
      Schedule t = mil, d;
      std::string part = day.substr(0, cut);
      int found = parse_team_game(part, 8, std::string(), d);
      CHECK_EQ(found, -1);
      CHECK(!take_today_game(t, found, d));
      CHECK_EQ(t.event_id, std::string("401908032"));  // left alone: the read fails
    }
    // Off today, or a game later today the team endpoint already names: it
    // answered, and the team endpoint's game stands.
    Schedule t = mil;
    CHECK(take_today_game(t, 0, Schedule{}));
    CHECK_EQ(t.event_id, std::string("401908032"));
    Schedule c = cle;
    CHECK(take_today_game(c, 1, cle_today));
    CHECK_EQ(c.event_id, std::string("401908023"));
  }

  // Soccer jumps the same way: CRU @ BRA at 25' (Brazil's Serie A, the same
  // documents as MLS and the Premier League, 2026-10-12).
  Schedule cru;
  CHECK(parse_team_str(slurp("fixtures/team_bra_cru_live.json"), cru));
  CHECK_EQ(cru.event_id, std::string("401841276"));  // CRU @ GRE, 10/18
  Schedule cru_now;
  CHECK(parse_team_game_str(slurp("fixtures/day_bra_20261012.json"), 2022, cru_now));
  CHECK_EQ(cru_now.event_id, std::string("401841260"));
  CHECK(today_game_first(cru, cru_now));
  // CHA's game that day is over: nothing on now.
  CHECK(!parse_team_game_str(slurp("fixtures/day_bra_20261012.json"), 9318, none));

  // College football too: FLA @ TEX at halftime, 2026-10-17. Texas's team
  // endpoint names next week's game; its conference's scoreboard (the group
  // the team endpoint gives) has the one on now.
  Schedule tex;
  CHECK(parse_team_str(slurp("fixtures/team_ncaa_tex_live.json"), tex));
  CHECK_EQ(tex.event_id, std::string("401856732"));  // MISS @ TEX, 10/24
  CHECK_EQ(tex.group, 8u);
  CHECK_EQ(team_day_url(League::NCAA, tex.group, parse_iso8601_z("2026-10-17T17:40Z") - 4 * 3600),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/college-football/scoreboard?groups=8&dates=20261017"));
  Schedule tex_now;
  CHECK(parse_team_game_str(slurp("fixtures/day_ncaa_20261017.json"), 251, tex_now));
  CHECK_EQ(tex_now.event_id, std::string("401856724"));
  CHECK(today_game_first(tex, tex_now));
  // Ole Miss plays later that day: both name the same game, nothing changes.
  Schedule miss, miss_today;
  CHECK(parse_team_game_str(slurp("fixtures/day_ncaa_20261017.json"), 145, miss_today));
  miss.event_id = miss_today.event_id;
  miss.kickoff_epoch = miss_today.kickoff_epoch;
  CHECK(!today_game_first(miss, miss_today));
  // A game the panel saw finish is passed over even while ESPN lists it live,
  // and a team that is off that day (Iowa) has nothing on now.
  CHECK(!parse_team_game_str(slurp("fixtures/day_ncaa_20261017.json"), 251, none, "401856724"));
  CHECK(!parse_team_game_str(slurp("fixtures/day_ncaa_20261017.json"), 2294, none));

  // College basketball reads its conference's scoreboard the same way, and
  // November and December are mostly non-conference games. The conference
  // scoreboard lists those too: on 2026-11-06 all ten Big Ten games were
  // non-conference (each conference's scoreboard matched groups=50 that day
  // and on the 11/2 opener), so Michigan's game with UConn is on Michigan's.
  Schedule mich;
  CHECK(parse_team_str(slurp("fixtures/team_mcbb_mich.json"), mich));
  CHECK_EQ(mich.group, 7u);
  CHECK_EQ(team_day_url(League::MCBB, mich.group, parse_iso8601_z("2026-11-07T01:30Z") - 4 * 3600),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/mens-college-basketball/scoreboard?groups=7&dates=20261106"));
  const std::string b1g = slurp("fixtures/day_mcbb_20261106.json");
  const struct {
    uint32_t team;
    const char *event;
  } b1g_games[] = {{2483, "401920717"}, {2509, "401926131"}, {194, "401916314"}, {164, "401926135"},
                   {275, "401920894"},  {kMichigan, "401920685"}, {77, "401920733"}, {135, "401916304"},
                   {2294, "401920726"}, {26, "401922219"}};
  for (const auto &g : b1g_games) {
    Schedule day;
    CHECK(parse_team_game_str(b1g, g.team, day));
    CHECK_EQ(day.event_id, std::string(g.event));
  }
  // The other side is on it too (UConn, Big East), and a Big Ten team that is
  // off that day (Illinois) has nothing.
  Schedule conn_day;
  CHECK(parse_team_game_str(b1g, kUConn, conn_day));
  CHECK_EQ(conn_day.event_id, std::string("401920685"));
  CHECK(!parse_team_game_str(b1g, 356, none));

  // The NFL keeps the game: NE @ CHI was final on 2026-10-22 and Chicago's
  // team endpoint still named it, while Memphis's (college, in overtime two
  // minutes later) named next week's. So the NFL skips the day read.
  Schedule chi;
  CHECK(parse_team_str(slurp("fixtures/team_nfl_chi_post.json"), chi));
  CHECK_EQ(chi.event_id, std::string("401873010"));  // NE @ CHI, final
  CHECK(chi.next_final);
  Schedule mem;
  CHECK(parse_team_str(slurp("fixtures/team_ncaa_mem_live.json"), mem));
  CHECK_EQ(mem.event_id, std::string("401862814"));  // ARMY @ MEM, 10/31
  CHECK(team_names_game_on_now(League::NFL));
  for (League l : {League::NCAA, League::MLB, League::NBA, League::WNBA, League::NHL, League::MLS, League::EPL,
                   League::MCBB})
    CHECK(!team_names_game_on_now(l));

  CHECK_EQ(team_day_url(League::NHL, 0, parse_iso8601_z("2026-10-09T15:00Z")),
           std::string("https://site.api.espn.com/apis/site/v2/sports/hockey/nhl/scoreboard?dates=20261009"));
  CHECK_EQ(team_day_url(League::MCBB, 8, parse_iso8601_z("2026-12-06T18:00Z")),
           std::string("https://site.api.espn.com/apis/site/v2/sports/basketball/mens-college-basketball/scoreboard?groups=8&dates=20261206"));
  CHECK_EQ(team_day_url(League::MLS, 0, parse_iso8601_z("2026-10-15T00:30Z")),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/usa.1/scoreboard?dates=20261014"));
  CHECK_EQ(team_day_url(League::EPL, 0, parse_iso8601_z("2026-10-21T19:00Z"), "uefa.champions"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/uefa.champions/scoreboard?dates=20261021"));
}

int run_football_golden();  // golden_football.cpp
int run_set_tests(int &checks);  // test_set.cpp
int run_fx_tests(int &checks);   // test_fx_playlists.cpp
int run_fx_theme_tests(int &checks);  // test_fx_theme.cpp

static void test_logo_lru() {
  using espn::LogoSlot;
  // Oldest idle, off-screen slot goes first.
  CHECK_EQ(espn::pick_evict({{300, false, false}, {100, false, false}, {200, false, false}}, 400), 1);
  // Across the millis() wrap: the slot used just before it is the oldest.
  CHECK_EQ(espn::pick_evict({{0xFFFFFF00u, false, false}, {50, false, false}, {10, false, false}}, 100), 0);
  // On screen or still downloading: never dropped, even when oldest.
  CHECK_EQ(espn::pick_evict({{100, false, true}, {150, true, false}, {200, false, false}}, 300), 2);
  // Nothing droppable.
  CHECK_EQ(espn::pick_evict({{100, true, false}, {200, false, true}}, 300), -1);
  CHECK_EQ(espn::pick_evict({}, 0), -1);
  // A failed logo is due once its wait has passed, including across the millis() wrap.
  CHECK(!espn::logo_retry_due(1000, 30000, 1000 + 30000 - 1));
  CHECK(espn::logo_retry_due(1000, 30000, 1000 + 30000));
  CHECK(espn::logo_retry_due(0xFFFFF000u, 30000, 0xFFFFF000u + 30000));
  CHECK(!espn::logo_retry_due(0xFFFFF000u, 30000, 0xFFFFF000u + 29999));
  // A board with new logos waits for both, then goes up; a cap ends the wait
  // for a logo that is slow, and one that failed is not waited for at all.
  CHECK(espn::logo_hold_over(false, false, 1000, 1000));
  CHECK(!espn::logo_hold_over(true, false, 1000, 1000));
  CHECK(!espn::logo_hold_over(false, true, 1000, 1000 + espn::LOGO_HOLD_MS - 1));
  CHECK(espn::logo_hold_over(true, true, 1000, 1000 + espn::LOGO_HOLD_MS));
  CHECK(espn::logo_hold_over(true, false, 0xFFFFF000u, 0xFFFFF000u + espn::LOGO_HOLD_MS));
  CHECK(!espn::logo_hold_over(true, false, 0xFFFFF000u, 0xFFFFF000u + espn::LOGO_HOLD_MS - 1));
  // A dark logo that 404s falls back to the plain one, the URL dark_logo made it from.
  std::string plain = "https://a.espncdn.com/i/teamlogos/soccer/500/436.png";
  std::string dark = espn::dark_logo(plain.c_str());
  CHECK_EQ(espn::plain_logo_url(dark),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/soccer/500/436.png&w=64&h=64"));
  CHECK_EQ(espn::plain_logo_url(espn::dark_logo("https://a.espncdn.com/i/teamlogos/nfl/500/scoreboard/dal.png")),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nfl/500/scoreboard/dal.png&w=64&h=64"));
  CHECK_EQ(espn::plain_logo_url(espn::dark_logo("https://a.espncdn.com/guid/593f7eb2/logos/default.png")),
           std::string("https://a.espncdn.com/combiner/i?img=/guid/593f7eb2/logos/default.png&w=64&h=64"));
  CHECK_EQ(espn::plain_logo_url("https://a.espncdn.com/combiner/i?img=/i/teamlogos/soccer/500/436.png&w=64&h=64"),
           std::string());
}

// The wait before a failed logo is asked for again: per logo, growing with each
// failure in a row, longer after a refusal, cleared when it loads.
static void test_logo_backoff() {
  uint8_t fails = 0;
  uint32_t wait = 0;
  // Ordinary failures: 30 s doubling to 10 min, jittered into the upper half.
  espn::logo_failed(fails, wait, false, 0, 0);
  CHECK_EQ(fails, 1);
  CHECK_EQ(wait, 15000u);
  espn::logo_failed(fails, wait, false, 0, 0);
  CHECK_EQ(wait, 30000u);
  espn::logo_failed(fails, wait, false, 0, 0);
  CHECK_EQ(wait, 60000u);
  espn::logo_failed(fails, wait, false, 0, 0);
  CHECK_EQ(fails, 4);
  CHECK_EQ(wait, 120000u);
  for (int i = 0; i < 20; i++)
    espn::logo_failed(fails, wait, false, 0, 300000);
  CHECK_EQ(wait, 600000u);
  // Each failure waits at least as long as the one before it, with no jitter.
  uint8_t f = 0;
  uint32_t w = 0, prev_floor = 0;
  for (int i = 0; i < 12; i++) {
    espn::logo_failed(f, w, false, 0, 0);
    CHECK(w >= prev_floor);
    prev_floor = w;
  }
  // A 403 or 429 starts at 5 min and stops at an hour.
  fails = 0;
  espn::logo_failed(fails, wait, true, 0, 0);
  CHECK_EQ(wait, 150000u);
  espn::logo_failed(fails, wait, true, 0, 300000);
  CHECK_EQ(wait, 600000u);
  for (int i = 0; i < 20; i++)
    espn::logo_failed(fails, wait, true, 0, 1800000);
  CHECK_EQ(wait, 3600000u);
  // A 404 (ESPN has no such logo) waits like a refusal: 5 min to an hour.
  fails = 0;
  espn::logo_failed(fails, wait, false, 0, 0, true);
  CHECK_EQ(wait, 150000u);
  for (int i = 0; i < 20; i++)
    espn::logo_failed(fails, wait, false, 0, 0, true);
  CHECK_EQ(wait, 1800000u);
  // A logo ESPN doesn't have, on screen for two hours at the shortest waits
  // (rnd 0). Worked out by hand: before, tries at 0, 15, 45, 105, 225 and
  // 465 s, then every 300 s to 7065 s, 28 tries of two requests (dark, then
  // plain); now tries at 0, 150, 450, 1050, 2250, 4050 and 5850 s, the
  // first two requests and the rest the plain one alone: 56 against 8.
  for (int missing = 0; missing < 2; missing++) {
    uint8_t n = 0;
    uint32_t w8 = 0, failed_at = 0;
    int requests = 0;
    for (uint32_t t = 0; t < 7200000u; t += 1000) {
      if (t != 0 && !espn::logo_retry_due(failed_at, w8, t))
        continue;
      requests += missing && t != 0 ? 1 : 2;
      espn::logo_failed(n, w8, false, 0, 0, missing != 0);
      failed_at = t;
    }
    CHECK_EQ(requests, missing ? 8 : 56);
  }
  // Retry-After longer than the schedule is honored, up to the hour.
  fails = 0;
  espn::logo_failed(fails, wait, true, 900000, 0);
  CHECK_EQ(wait, 900000u);
  fails = 0;
  espn::logo_failed(fails, wait, true, 9000000, 0);
  CHECK_EQ(wait, 3600000u);
  // A refusal after plain failures lands on the refusal schedule for its place in the run.
  fails = 2;
  espn::logo_failed(fails, wait, true, 0, 300000);
  CHECK_EQ(wait, 900000u);
  // The count saturates instead of wrapping back to a short wait.
  fails = 255;
  wait = 0;
  espn::logo_failed(fails, wait, false, 0, 0);
  CHECK_EQ(fails, 255);
  CHECK_EQ(wait, 300000u);
  // A logo that loads clears its own wait and count, and the next failure starts over.
  espn::logo_loaded(fails, wait);
  CHECK_EQ(fails, 0);
  CHECK_EQ(wait, 0u);
  espn::logo_failed(fails, wait, false, 0, 0);
  CHECK_EQ(fails, 1);
  CHECK_EQ(wait, 15000u);
  // Two logos keep separate runs: one failing for the fifth time does not slow the other's first retry.
  uint8_t fails_a = 4, fails_b = 0;
  uint32_t wait_a = 0, wait_b = 0;
  espn::logo_failed(fails_a, wait_a, false, 0, 0);
  espn::logo_failed(fails_b, wait_b, false, 0, 0);
  CHECK_EQ(wait_a, 240000u);
  CHECK_EQ(wait_b, 15000u);
}

// Counts what the parsers allocate through the hook the firmware points at PSRAM
struct CountingAllocator : ArduinoJson::Allocator {
  int calls = 0;
  int live = 0;
  void *allocate(size_t size) override {
    calls++;
    live++;
    return malloc(size);
  }
  void deallocate(void *ptr) override {
    if (ptr != nullptr)
      live--;
    free(ptr);
  }
  void *reallocate(void *ptr, size_t size) override {
    if (ptr == nullptr) {
      calls++;
      live++;
    }
    return realloc(ptr, size);
  }
};

static void test_json_allocator() {
  CountingAllocator counting;
  espn::set_json_allocator(&counting);
  std::string json = slurp("fixtures/scoreboard_ncaa_live.json");
  GameSnapshot s;
  CHECK(parse_scoreboard_str(json, kPostEvent, kBallState, s));
  CHECK_EQ(s.team_score, 3);
  Schedule sch;
  CHECK(parse_team_str(slurp("fixtures/team_nfl_dal.json"), sch));
  CHECK(counting.calls > 0);
  CHECK_EQ(counting.live, 0);  // every document freed its memory
  espn::set_json_allocator(nullptr);
  int before = counting.calls;
  GameSnapshot again;
  CHECK(parse_scoreboard_str(json, kPostEvent, kBallState, again));
  CHECK_EQ(counting.calls, before);  // back on the default heap
}

// The device page's TZ_ALIASES (app.js): the zone in the list that each browser
// zone outside it uses.
static std::map<std::string, std::string> page_tz_aliases() {
  std::string js = slurp("../firmware/web/app.js");
  size_t a = js.find("const TZ_ALIASES = {"), b = js.find("};", a);
  CHECK(a != std::string::npos && b != std::string::npos);
  std::map<std::string, std::string> aliases;
  if (a != std::string::npos && b != std::string::npos) {
    const std::string block = js.substr(a, b - a);
    for (size_t i = block.find('"'); i != std::string::npos; i = block.find('"', i)) {
      size_t e1 = block.find('"', i + 1), s2 = block.find('"', e1 + 1), e2 = block.find('"', s2 + 1);
      if (e2 == std::string::npos)
        break;
      aliases[block.substr(i + 1, e1 - i - 1)] = block.substr(s2 + 1, e2 - s2 - 1);
      i = e2 + 1;
    }
  }
  return aliases;
}

static void test_timezone_index() {
  // Names first: the app sends one, so a reordered list can't pick a wrong zone.
  CHECK_EQ(espn::timezone_index("US Central"), 1);
  CHECK_EQ(espn::timezone_index("America/Chicago"), 1);
  CHECK_EQ(espn::timezone_index("Australia Eastern"), 12);
  CHECK_EQ(espn::timezone_index("Australia/Sydney"), 12);
  CHECK_EQ(espn::timezone_index("UTC"), 13);
  // Positions still work for the device page, which is built from this list.
  CHECK_EQ(espn::timezone_index("0"), 0);
  CHECK_EQ(espn::timezone_index("13"), 13);
  CHECK_EQ(espn::timezone_index("America/Vancouver"), 14);
  CHECK_EQ(espn::timezone_index("16"), 16);
  CHECK_EQ(espn::timezone_index("17"), -1);
  CHECK_EQ(espn::timezone_index("99999999999999999999"), -1);
  // Nothing close enough to guess at.
  CHECK_EQ(espn::timezone_index("us central"), -1);
  CHECK_EQ(espn::timezone_index("America/Detroit"), -1);
  CHECK_EQ(espn::timezone_index("-1"), -1);
  CHECK_EQ(espn::timezone_index("1a"), -1);
  CHECK_EQ(espn::timezone_index(""), -1);
  CHECK_EQ(espn::timezone_index(nullptr), -1);
  // Every row answers to its own name and IANA name.
  for (size_t i = 0; i < espn::kTimezoneCount; i++) {
    CHECK_EQ(espn::timezone_index(espn::kTimezones[i].name), (int) i);
    CHECK_EQ(espn::timezone_index(espn::kTimezones[i].iana), (int) i);
  }
  // Panels save the position, so no row moves: a new zone goes at the end.
  static const char *const kSaved[] = {"US Eastern",  "US Central",      "US Mountain",         "US Arizona",
                                       "US Pacific",  "US Alaska",       "US Hawaii",           "Canada Atlantic",
                                       "Canada Newfoundland", "Mexico City", "UK and Ireland", "Central Europe",
                                       "Australia Eastern", "UTC", "British Columbia and Yukon",
                                       "Alberta and Saskatchewan", "Manitoba"};
  CHECK(espn::kTimezoneCount >= sizeof(kSaved) / sizeof(kSaved[0]));
  for (size_t i = 0; i < sizeof(kSaved) / sizeof(kSaved[0]) && i < espn::kTimezoneCount; i++)
    CHECK_EQ(std::string(espn::kTimezones[i].name), std::string(kSaved[i]));
  // The device page's browser-zone aliases each point at a zone in the list.
  std::map<std::string, std::string> aliases = page_tz_aliases();
  CHECK(aliases.size() > 20);
  for (const auto &kv : aliases) {
    if (espn::timezone_index(kv.second.c_str()) < 0)
      printf("alias %s points at %s, not in kTimezones\n", kv.first.c_str(), kv.second.c_str());
    CHECK(espn::timezone_index(kv.second.c_str()) >= 0);
  }
  // Ojinaga keeps US Central time since tzdata 2022g; Ciudad Juarez keeps Mountain.
  CHECK_EQ(aliases["America/Ojinaga"], std::string("America/Chicago"));
  CHECK_EQ(aliases["America/Ciudad_Juarez"], std::string("America/Denver"));
  // Western Canada, with the rule its clocks keep: British Columbia, Alberta
  // and Manitoba stopped changing them in 2026, Yukon and Saskatchewan
  // earlier. Copied from tzdata 2026f, the last line of each zone's file.
  static const struct {
    const char *name, *posix;
  } kWest[] = {
      {"America/Vancouver", "MST7"},     {"America/Creston", "MST7"},     {"America/Dawson_Creek", "MST7"},
      {"America/Fort_Nelson", "MST7"},   {"America/Whitehorse", "MST7"},  {"America/Dawson", "MST7"},
      {"America/Edmonton", "CST6"},      {"America/Yellowknife", "CST6"}, {"America/Inuvik", "CST6"},
      {"America/Regina", "CST6"},        {"America/Swift_Current", "CST6"},
      {"America/Winnipeg", "EST5"},      {"America/Rainy_River", "EST5"},
      {"Canada/Pacific", "MST7"},        {"Canada/Yukon", "MST7"},        {"Canada/Mountain", "CST6"},
      {"Canada/Saskatchewan", "CST6"},   {"Canada/Central", "EST5"},
  };
  for (const auto &z : kWest) {
    const auto to = aliases.find(z.name);
    const int i = espn::timezone_index(to != aliases.end() ? to->second.c_str() : z.name);
    const std::string got = i >= 0 ? espn::kTimezones[i].posix : "no zone";
    if (got != z.posix)
      printf("a browser on %s: want %s, the page picks %s\n", z.name, z.posix, got.c_str());
    CHECK_EQ(got, std::string(z.posix));
  }
}

// Every name a browser in the US can report, with the rule its clocks keep:
// all of zone.tab's US zones and the older names tzdata links to them (Chrome
// reports America/Indianapolis for America/Indiana/Indianapolis). Copied from
// tzdata 2026f, the last line of each zone's file, so the machine that runs
// this doesn't have to have the same release.
static void test_us_browser_zones() {
  struct Rule {
    const char *posix;
    std::vector<const char *> names;
  };
  static const Rule kRules[] = {
      {"EST5EDT,M3.2.0,M11.1.0",
       {"America/New_York", "America/Detroit", "America/Fort_Wayne", "America/Indiana/Indianapolis",
        "America/Indiana/Marengo", "America/Indiana/Petersburg", "America/Indiana/Vevay",
        "America/Indiana/Vincennes", "America/Indiana/Winamac", "America/Indianapolis",
        "America/Kentucky/Louisville", "America/Kentucky/Monticello", "America/Louisville", "EST5EDT",
        "US/East-Indiana", "US/Eastern", "US/Michigan"}},
      {"CST6CDT,M3.2.0,M11.1.0",
       {"America/Chicago", "America/Indiana/Knox", "America/Indiana/Tell_City", "America/Knox_IN",
        "America/Menominee", "America/North_Dakota/Beulah", "America/North_Dakota/Center",
        "America/North_Dakota/New_Salem", "CST6CDT", "US/Central", "US/Indiana-Starke"}},
      {"MST7MDT,M3.2.0,M11.1.0",
       {"America/Denver", "America/Boise", "America/Shiprock", "MST7MDT", "Navajo", "US/Mountain"}},
      {"MST7", {"America/Phoenix", "MST", "US/Arizona"}},
      {"PST8PDT,M3.2.0,M11.1.0", {"America/Los_Angeles", "PST8PDT", "US/Pacific"}},
      {"AKST9AKDT,M3.2.0,M11.1.0",
       {"America/Anchorage", "America/Juneau", "America/Metlakatla", "America/Nome", "America/Sitka",
        "America/Yakutat", "US/Alaska"}},
      {"HST10", {"Pacific/Honolulu", "HST", "US/Hawaii"}},
      // No zone in the list keeps these: the page says so and leaves the
      // panel's zone alone, rather than setting one that is an hour off.
      {nullptr, {"America/Adak", "America/Atka", "US/Aleutian", "America/Puerto_Rico", "Pacific/Guam"}},
  };
  const std::map<std::string, std::string> aliases = page_tz_aliases();
  for (const Rule &r : kRules) {
    for (const char *name : r.names) {
      const auto a = aliases.find(name);
      const int i = espn::timezone_index(a != aliases.end() ? a->second.c_str() : name);
      const std::string want = r.posix != nullptr ? r.posix : "no zone";
      const std::string got = i >= 0 ? espn::kTimezones[i].posix : "no zone";
      if (got != want)
        printf("a browser on %s: want %s, the page picks %s\n", name, want.c_str(), got.c_str());
      CHECK_EQ(got, want);
    }
  }
}

// Recorded 2026-10-08 from the 2025-26 postseason, see fixtures/README.md
static void test_postseason() {
  TickerOptions all;
  // CFP quarterfinal at the Rose Bowl, a neutral site, from both sides
  std::string qf = slurp("fixtures/scoreboard_ncaa_cfp_quarterfinals.json");
  GameSnapshot ala;
  CHECK(parse_scoreboard_str(qf, "401769072", 333, ala));
  CHECK(ala.state == GameState::POST);
  CHECK(ala.completed);
  CHECK_EQ(ala.team_score, 3);
  CHECK_EQ(ala.opp_score, 38);
  CHECK(!ala.team_winner);
  CHECK_EQ(ala.venue, std::string("Rose Bowl"));
  CHECK_EQ(status_text(ala, all, ""), std::string("Final | #9 ALA 11-4 | #1 IU 14-0"));
  GameSnapshot iu;
  CHECK(parse_scoreboard_str(qf, "401769072", 84, iu));
  CHECK(iu.team_winner);
  CHECK_EQ(iu.opp_abbr, std::string("ALA"));
  // The My team poll filters by our conference. ESPN lists a game under
  // both teams' conferences, so SEC (8) finds Alabama's Rose Bowl.
  CHECK_EQ(scoreboard_url(League::NCAA, 8, ala.kickoff_epoch),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/college-football/scoreboard"
                       "?groups=8&dates=20260101"));

  // National championship: 7:30 PM Eastern is 00:30 UTC the next day
  std::string final_json = slurp("fixtures/scoreboard_ncaa_cfp_final.json");
  GameSnapshot mia;
  CHECK(parse_scoreboard_str(final_json, "401769076", 2390, mia));
  CHECK(mia.completed);
  CHECK_EQ(mia.team_score, 21);
  CHECK_EQ(mia.opp_score, 27);
  CHECK(!mia.team_winner);
  CHECK(scoreboard_url(League::NCAA, 1, mia.kickoff_epoch).find("&dates=20260119") != std::string::npos);

  // Conference title game that went to overtime
  GameSnapshot duke;
  CHECK(parse_scoreboard_str(slurp("fixtures/scoreboard_ncaa_conf_titles.json"), "401777328", 150, duke));
  CHECK(duke.completed);
  CHECK(duke.team_winner);
  CHECK_EQ(duke.short_detail, std::string("Final/OT"));
  CHECK_EQ(status_text(duke, all, ""), std::string("Final | DUKE 8-5 | #17 UVA 10-3"));
  // Played at a neutral site, with Duke as ESPN's away side; the FCS game
  // on campus the same day is not neutral.
  CHECK(duke.neutral_site);
  CHECK(!duke.team_home);
  GameSnapshot ndsu;
  CHECK(parse_scoreboard_str(slurp("fixtures/scoreboard_ncaa_conf_titles.json"), "401836198", 2449, ndsu));
  CHECK(!ndsu.neutral_site);
  CHECK(ndsu.team_home);

  // NFL wild card and the Super Bowl
  GameSnapshot chi;
  CHECK(parse_scoreboard_str(slurp("fixtures/scoreboard_nfl_wild_card.json"), "401772981", 3, chi));
  CHECK(chi.completed);
  CHECK(chi.team_winner);
  CHECK_EQ(chi.team_score, 31);
  CHECK_EQ(chi.opp_score, 27);
  GameSnapshot sea;
  CHECK(parse_scoreboard_str(slurp("fixtures/scoreboard_nfl_super_bowl.json"), "401772988", 26, sea));
  CHECK(sea.completed);
  CHECK(sea.team_winner);
  CHECK_EQ(sea.opp_abbr, std::string("NE"));
  CHECK_EQ(sea.venue, std::string("Levi's Stadium"));
  CHECK(scoreboard_url(League::NFL, 0, sea.kickoff_epoch).find("?dates=20260208") != std::string::npos);

  // Game names from competitions[0].notes[0].headline
  CHECK_EQ(ala.game_name, std::string("Rose Bowl"));
  CHECK_EQ(mia.game_name, std::string("CFP Championship"));
  CHECK_EQ(duke.game_name, std::string("ACC Championship"));
  CHECK_EQ(chi.game_name, std::string("NFC Wild Card"));
  CHECK_EQ(sea.game_name, std::string("Super Bowl LX"));
}

// Alabama's Gasparilla Bowl against Cincinnati (Fri 12/18/2026, 2:30 PM
// Eastern in Tampa), recorded before, during and after the game: the reads a
// My team panel makes of a bowl team, see fixtures/README.md.
static void test_bowl_team() {
  const uint32_t kAlabama = 333, kCincinnati = 2132;
  const std::string kGasparilla = "401874406";
  const int64_t kickoff = 1797622200;  // 2026-12-18 19:30 UTC: 20805 days of 86400 s, plus 19.5 h

  // The team endpoint an hour before kickoff names the bowl.
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_ncaa_ala_bowl.json"), s));
  CHECK_EQ(s.event_id, kGasparilla);
  CHECK_EQ(s.kickoff_epoch, kickoff);
  CHECK_EQ(s.group, (uint32_t) 8);
  CHECK_EQ(s.team_record, std::string("9-3"));
  CHECK_EQ(s.opp_id, kCincinnati);
  CHECK_EQ(s.opp_abbr, std::string("CIN"));
  CHECK(s.neutral && !s.time_tbd && !s.next_final);

  // Three minutes after the listed kickoff it has no next game at all, so the day's
  // conference scoreboard is the only place left to find the bowl.
  Schedule on;
  CHECK(parse_team_str(slurp("fixtures/team_ncaa_ala_bowl_live.json"), on));
  CHECK(on.valid && on.event_id.empty());
  CHECK_EQ(on.group, (uint32_t) 8);
  CHECK_EQ(team_day_url(League::NCAA, 8, kickoff),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/college-football/scoreboard"
                       "?groups=8&dates=20261218"));
  const std::string live_json = slurp("fixtures/scoreboard_ncaa_bowl_live.json");
  Schedule day;
  CHECK(parse_team_game_str(live_json, kAlabama, day));
  CHECK_EQ(day.event_id, kGasparilla);
  CHECK_EQ(day.kickoff_epoch, kickoff);
  // The SEC's scoreboard lists the bowl for the Big 12 side too.
  Schedule cin;
  CHECK(parse_team_game_str(live_json, kCincinnati, cin));
  CHECK_EQ(cin.event_id, kGasparilla);

  GameSnapshot live;
  CHECK(parse_scoreboard_str(live_json, kGasparilla, kAlabama, live));
  CHECK(live.state == GameState::IN);
  CHECK_EQ(live.team_score, 34);
  CHECK_EQ(live.opp_score, 17);
  CHECK_EQ(live.period, 4);
  CHECK_EQ(live.possession, 2);  // Cincinnati has the ball
  CHECK_EQ(live.short_down_distance, std::string("3rd & 9"));
  CHECK_EQ(live.game_name, std::string("Gasparilla Bowl"));
  CHECK_EQ(live.venue, std::string("Raymond James Stadium"));
  CHECK(live.neutral_site);

  // The final, from both sides. The records count the bowl here at once.
  const std::string final_json = slurp("fixtures/scoreboard_ncaa_bowl_final.json");
  GameSnapshot ala, bearcats;
  CHECK(parse_scoreboard_str(final_json, kGasparilla, kAlabama, ala));
  CHECK(ala.state == GameState::POST && ala.completed && ala.team_winner);
  CHECK_EQ(ala.team_score, 37);
  CHECK_EQ(ala.opp_score, 27);
  CHECK_EQ(ala.game_name, std::string("Gasparilla Bowl"));
  CHECK_EQ(status_text(ala, TickerOptions(), ""), std::string("Final | #13 ALA 10-3 | CIN 6-7"));
  CHECK(parse_scoreboard_str(final_json, kGasparilla, kCincinnati, bearcats));
  CHECK(bearcats.completed && !bearcats.team_winner);
  CHECK_EQ(bearcats.team_score, 27);
  Schedule over;
  CHECK(!parse_team_game_str(final_json, kAlabama, over));  // nothing left to play that day

  // The team's schedule once ESPN's season has moved on to the postseason
  // (from 12/13 without asking for it): the bowl alone, no regular season, so
  // the record comes from the team read.
  SeasonRead bowl;
  CHECK(parse_season_str(slurp("fixtures/schedule_ncaa_ala_2026_post.json"), kAlabama, bowl));
  CHECK_EQ(bowl.year, 2026);
  CHECK_EQ(bowl.type, 3);
  CHECK(bowl.next.empty());
  CHECK(bowl.post && bowl.post_won);
  CHECK_EQ((int) bowl.finals(), 0);
  CHECK_EQ(season_record(bowl, Sport::FOOTBALL, "9-3"), std::string("9-3"));
  CHECK_EQ(recap_body(bowl, Sport::FOOTBALL, "9-3"), std::string("9-3\nwon Gasparilla Bowl"));
  CHECK(!season_wants_post(bowl, Sport::FOOTBALL, false));

  // The same scoreboard URL on 12/13 and 12/14 answered with every SEC bowl,
  // 12/18 to 1/2, not the one day asked for. Each team's own game is still
  // the one found, whichever side the SEC team is on.
  const std::string sec = slurp("fixtures/scoreboard_ncaa_sec_bowls.json");
  struct {
    uint32_t team;
    const char *event, *opp, *name;
  } const kBowlGames[] = {
      {333, "401874406", "CIN", "Gasparilla Bowl"},      // Alabama, Big 12 opponent
      {2, "401874427", "LOU", "Gator Bowl"},             // Auburn, ACC
      {96, "401874428", "PSU", "Music City Bowl"},       // Kentucky, Big Ten
      {57, "401874429", "NEB", "ReliaQuest Bowl"},       // Florida, ESPN's away side
      {30, "401874430", "MISS", "Las Vegas Bowl"},       // USC, the Big Ten side
      {142, "401874431", "BAY", "Texas Bowl"},           // Missouri, Big 12
  };
  for (const auto &g : kBowlGames) {
    Schedule found;
    CHECK(parse_team_game_str(sec, g.team, found));
    CHECK_EQ(found.event_id, std::string(g.event));
    GameSnapshot snap;
    CHECK(parse_scoreboard_str(sec, g.event, g.team, snap));
    CHECK(snap.state == GameState::PRE);
    CHECK_EQ(snap.opp_abbr, std::string(g.opp));
    CHECK_EQ(snap.game_name, std::string(g.name));
    CHECK(snap.neutral_site);
  }
  Schedule none;
  CHECK(!parse_team_game_str(sec, 103, none));  // Boston College, no bowl
}

// Home Assistant's line: no per-play parts, so it only moves on state and score.
static void test_ha_status_text() {
  GameSnapshot s = live(24, 21);
  s.down_distance = "3rd & 10 at BOIS 25";
  s.short_down_distance = "3rd & 10";
  s.short_detail = "15:00 - 4th";
  s.last_play = "End of 3rd quarter.";
  CHECK_EQ(ha_status_text(s, ""), std::string("Live | DAL 24, PHI 21"));
  s.last_play = "Prescott pass to Lamb for 12 yards";
  s.short_detail = "8:12 - 4th";
  CHECK_EQ(ha_status_text(s, ""), std::string("Live | DAL 24, PHI 21"));
  GameSnapshot h = live(14, 7);
  h.short_detail = "Halftime";
  CHECK_EQ(ha_status_text(h, ""), std::string("Halftime | DAL 14, PHI 7"));
  GameSnapshot p = live(0, 0, GameState::PRE);
  p.odds = "SEA -3.5";
  p.venue = "Lumen Field";
  p.short_detail = "10/15 - 8:20 PM EDT";
  CHECK_EQ(ha_status_text(p, "Wed 7:20 PM"), std::string("DAL vs PHI | Wed 7:20 PM"));
  CHECK_EQ(ha_status_text(p, ""), std::string("DAL vs PHI | 10/15 - 8:20 PM EDT"));
  p.game_name = "Rose Bowl";
  CHECK_EQ(ha_status_text(p, "Jan 1 4:00 PM"), std::string("Rose Bowl | DAL vs PHI | Jan 1 4:00 PM"));
  GameSnapshot f = live(31, 28, GameState::POST);
  f.team_record = "5-1";
  CHECK_EQ(ha_status_text(f, ""), std::string("Final | DAL 31, PHI 28"));
  GameSnapshot pp = live(0, 0, GameState::POST);
  pp.completed = false;
  pp.short_detail = "Postponed";
  CHECK_EQ(ha_status_text(pp, ""), std::string("Postponed | DAL 0, PHI 0"));
  CHECK_EQ(ha_status_text(GameSnapshot{}, ""), std::string("No upcoming game"));
}

static void test_short_game_name() {
  // Every headline in the recorded fixtures
  CHECK_EQ(short_game_name("College Football Playoff Quarterfinal at the Rose Bowl Presented by Prudential"),
           std::string("Rose Bowl"));
  CHECK_EQ(short_game_name("College Football Playoff Quarterfinal at the Allstate Sugar Bowl"),
           std::string("Sugar Bowl"));
  CHECK_EQ(short_game_name("College Football Playoff Quarterfinal at the Capital One Orange Bowl"),
           std::string("Orange Bowl"));
  CHECK_EQ(short_game_name("College Football Playoff National Championship Presented by AT&T"),
           std::string("CFP Championship"));
  CHECK_EQ(short_game_name("SEC Championship"), std::string("SEC Championship"));
  CHECK_EQ(short_game_name("Big 12 Championship"), std::string("Big 12 Championship"));
  CHECK_EQ(short_game_name("FCS Championship - Second Round"), std::string("FCS Championship - Second Round"));
  CHECK_EQ(short_game_name("NFC Wild Card Playoffs"), std::string("NFC Wild Card"));
  CHECK_EQ(short_game_name("Super Bowl LX"), std::string("Super Bowl LX"));
  CHECK_EQ(short_game_name("NFL Melbourne Game"), std::string("NFL Melbourne Game"));
  CHECK_EQ(short_game_name("Aflac Kickoff"), std::string("Aflac Kickoff"));
  CHECK_EQ(short_game_name("Liberty Mutual Music City Kickoff"), std::string("Liberty Mutual Music City Kickoff"));
  // Bowl names as ESPN has listed them in past seasons
  CHECK_EQ(short_game_name("Rose Bowl Game Presented by Prudential"), std::string("Rose Bowl"));
  CHECK_EQ(short_game_name("Goodyear Cotton Bowl Classic"), std::string("Cotton Bowl"));
  CHECK_EQ(short_game_name("College Football Playoff Semifinal at the Vrbo Fiesta Bowl"), std::string("Fiesta Bowl"));
  CHECK_EQ(short_game_name("SRS Distribution Las Vegas Bowl"), std::string("Las Vegas Bowl"));
  CHECK_EQ(short_game_name("Tony the Tiger Sun Bowl"), std::string("Sun Bowl"));
  CHECK_EQ(short_game_name("Snoop Dogg Arizona Bowl presented by Gin & Juice by Dre and Snoop"),
           std::string("Arizona Bowl"));
  CHECK_EQ(short_game_name("LA Bowl Hosted by Gronk"), std::string("LA Bowl"));
  // ESPN abbreviates the sponsor too (event_mcbb_ot.json)
  CHECK_EQ(short_game_name("Ivy League Tournament pres. by TIAA - Final"), std::string("Ivy League Tournament"));
  // Notes that are a result or a schedule change are no name
  CHECK_EQ(short_game_name("Paris Saint-Germain win 4-3 on penalties"), std::string(""));
  CHECK_EQ(short_game_name("Rain - Makeup date April 5"), std::string(""));
  CHECK_EQ(short_game_name("Sun Bowl presented by Win Inc"), std::string("Sun Bowl"));  // the sponsor goes first
  CHECK_EQ(short_game_name("NLCS - Game 2"), std::string("NLCS - Game 2"));
  CHECK_EQ(short_game_name("East 1st Round - Game 2"), std::string("East 1st Round - Game 2"));
  CHECK_EQ(short_game_name("Duke's Mayo Bowl"), std::string("Duke's Mayo Bowl"));
  CHECK_EQ(short_game_name("College Football Playoff First Round Game"), std::string("CFP First Round Game"));
  CHECK_EQ(short_game_name("AFC Divisional Playoffs"), std::string("AFC Divisional"));
  CHECK_EQ(short_game_name("AFC Championship"), std::string("AFC Championship"));
  CHECK_EQ(short_game_name("Pro Bowl Games"), std::string("Pro Bowl Games"));
  CHECK_EQ(short_game_name("NFL London Games"), std::string("NFL London Games"));
  CHECK_EQ(short_game_name(""), std::string(""));
  // Kickoff windows for TBD college games come in the same notes (2026-10-24 SEC slate)
  CHECK_EQ(short_game_name("FLEX: 3:30 - 4:30pm OR 6 - 8pm ET start"), std::string(""));
  CHECK_EQ(short_game_name("AFTERNOON: 3:30 - 4:30pm ET start"), std::string(""));
  CHECK_EQ(short_game_name("NIGHT: 6 - 8pm ET start"), std::string(""));
  CHECK_EQ(short_game_name("Kickoff 7 PM ET"), std::string(""));
}

// The abbreviation badge's colors (badge.h), the app's rules.
static void test_badge() {
  // Luminance: black, white, and the app's 0.6 text threshold.
  CHECK_EQ(badge_luminance(0x000000), 0);
  CHECK_EQ(badge_luminance(0xFFFFFF), 1000);
  CHECK(badge_luminance(0xF2A900) > kBadgeDarkTextLum);   // gold: black text
  CHECK(badge_luminance(0x1E5AA8) < kBadgeDarkTextLum);   // blue: white text
  CHECK(badge_luminance(0xC8102E) < kBadgeDarkTextLum);   // red: white text
  // A second color that differs from the fill is the ring.
  BadgeStyle b = badge_style(0x1E5AA8, 0xF4F6F8);
  CHECK(b.fill == 0x1E5AA8 && b.has_ring && b.ring == 0xF4F6F8 && !b.dark_text);
  // The same color twice is no ring, and a mid-tone fill needs none.
  b = badge_style(0x1E5AA8, 0x1E5AA8);
  CHECK(!b.has_ring);
  // A near-black fill would vanish on the panel: a gray ring stands in when
  // it has no ring or its ring is as dark.
  b = badge_style(0x000000, 0x000000);
  CHECK(b.has_ring && b.ring == kBadgeNeutralRing);
  b = badge_style(0x101010, 0x080808);
  CHECK(b.has_ring && b.ring == kBadgeNeutralRing);
  // A near-black fill with a visible ring keeps that ring.
  b = badge_style(0x000000, 0xC8102E);
  CHECK(b.has_ring && b.ring == 0xC8102E && !b.dark_text);
  // A light fill takes black text and keeps its own ring.
  b = badge_style(0xF4F6F8, 0x1E5AA8);
  CHECK(b.dark_text && b.has_ring && b.ring == 0x1E5AA8);
  // ESPN's hex color as RGB, black when it has none or sends something that
  // is not a color.
  CHECK_EQ(badge_rgb("005730"), 0x005730u);
  CHECK_EQ(badge_rgb("c8102e"), 0xC8102Eu);
  CHECK_EQ(badge_rgb(""), 0u);
  CHECK_EQ(badge_rgb("12345"), 0u);
  CHECK_EQ(badge_rgb("GG0000"), 0u);
  // The panel's letters: the team color when it reads on black, else the
  // second color, else white.
  CHECK_EQ(badge_text(0x1F8A3B, 0xE9D27A), 0x1F8A3Bu);  // green
  CHECK_EQ(badge_text(0xF2A900, 0x000000), 0xF2A900u);  // gold
  CHECK_EQ(badge_text(0xC8102E, 0x000000), 0xC8102Eu);  // red
  CHECK_EQ(badge_text(0x0C2340, 0xC99700), 0xC99700u);  // navy: its gold
  CHECK_EQ(badge_text(0x7A0019, 0xFFFFFF), 0xFFFFFFu);  // maroon: its white
  CHECK_EQ(badge_text(0x7A0019, 0x041E42), kBadgeNoColorText);  // both dark
  CHECK_EQ(badge_text(0x005730, 0xFFB81C), 0xFFB81Cu);  // dark green: its gold
  CHECK_EQ(badge_text(0x33006F, 0x000000), kBadgeNoColorText);  // deep purple
  CHECK_EQ(badge_text(0x4E2A84, 0x000000), 0x4E2A84u);  // purple
  CHECK_EQ(badge_text(0x0000FF, 0x000000), 0x0000FFu);  // full blue lights well
  CHECK_EQ(badge_peak(0x0C2340), 0x40);
  CHECK_EQ(badge_text(0, 0), kBadgeNoColorText);        // no color at all
  CHECK_EQ(badge_text(badge_rgb("000000"), 0), kBadgeNoColorText);
  // The second color comes from ESPN's alternateColor: FIU is navy 091f3f
  // with gold c3993f, JXST red cc0000 with black.
  GameSnapshot g;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_live.json"), Sport::FOOTBALL, 2229, g));
  CHECK_EQ(g.team_alt, 0xC3993Fu);
  CHECK_EQ(g.opp_alt, 0u);
  CHECK_EQ(badge_text(badge_rgb(g.team_color), g.team_alt), 0xC3993Fu);
  CHECK_EQ(badge_text(badge_rgb(g.opp_color), g.opp_alt), 0xCC0000u);
}

// The demo build's matchups, made-up teams and script (demo.h).
static void test_demo() {
  auto abbrs = [](DemoMatchup m) { return std::string(m.home->abbr) + "-" + m.away->abbr; };
  // No picks: favorite #1 at home when it is in the league, else the stock game.
  CHECK(abbrs(demo_matchup(DemoKind::PRO, 0, 0, nullptr)) == "DAL-PHI");
  CHECK(abbrs(demo_matchup(DemoKind::PRO, 0, 0, find_team(League::NFL, 12))) == "KC-PHI");
  CHECK(abbrs(demo_matchup(DemoKind::PRO, 0, 0, find_team(League::NCAA, 333))) == "DAL-PHI");
  CHECK(abbrs(demo_matchup(DemoKind::COLLEGE, 0, 0, find_team(League::NCAA, 333))) == "ALA-MICH");
  CHECK(abbrs(demo_matchup(DemoKind::COLLEGE, 0, 0, find_team(League::NFL, 6))) == "OSU-MICH");
  // A panel that follows the stock opponent plays the stock home team instead.
  CHECK(abbrs(demo_matchup(DemoKind::PRO, 0, 0, find_team(League::NFL, 21))) == "PHI-DAL");
  CHECK(abbrs(demo_matchup(DemoKind::COLLEGE, 0, 0, find_team(League::NCAA, 130))) == "MICH-OSU");
  // Picks win, and a pick from the other league is no pick.
  CHECK(abbrs(demo_matchup(DemoKind::PRO, 26, 25, find_team(League::NFL, 6))) == "SEA-SF");
  CHECK(abbrs(demo_matchup(DemoKind::PRO, 333, 0, find_team(League::NFL, 6))) == "DAL-PHI");
  // The same team on both sides never happens.
  CHECK(abbrs(demo_matchup(DemoKind::PRO, 26, 26, find_team(League::NFL, 6))) == "SEA-PHI");
  CHECK(abbrs(demo_matchup(DemoKind::PRO, 0, 6, find_team(League::NFL, 6))) == "DAL-PHI");

  // Made-up teams: unique, and never a real team's abbreviation.
  for (size_t i = 0; i < kMadeUpTeamCount; i++) {
    for (size_t j = i + 1; j < kMadeUpTeamCount; j++)
      CHECK(std::string(kMadeUpTeams[i].abbr) != kMadeUpTeams[j].abbr);
    for (size_t t = 0; t < kTeamCount; t++)
      CHECK(std::string(kMadeUpTeams[i].abbr) != kTeams[t].abbr);
  }
  CHECK(std::string(demo_made_up(DemoKind::PRO, true).abbr) != demo_made_up(DemoKind::COLLEGE, true).abbr);
  // Nothing real anywhere in the demo's teams: no real team's name, and a
  // second color that gives every badge a ring (badge.h never needs the gray
  // fallback for them).
  for (size_t i = 0; i < kMadeUpTeamCount; i++) {
    for (size_t t = 0; t < kTeamCount; t++)
      CHECK(std::string(kMadeUpTeams[i].name) != kTeams[t].name);
    CHECK(kMadeUpTeams[i].alt != kMadeUpTeams[i].rgb);
    BadgeStyle b = badge_style(kMadeUpTeams[i].rgb, kMadeUpTeams[i].alt);
    CHECK(b.has_ring && b.ring == kMadeUpTeams[i].alt && b.fill == kMadeUpTeams[i].rgb);
  }
  // White letters on the blue, red and green fills; black on the gold one.
  CHECK(!badge_style(demo_made_up(DemoKind::PRO, true).rgb, 0).dark_text);
  CHECK(!badge_style(demo_made_up(DemoKind::PRO, false).rgb, 0).dark_text);
  CHECK(!badge_style(demo_made_up(DemoKind::COLLEGE, true).rgb, 0).dark_text);
  CHECK(badge_style(demo_made_up(DemoKind::COLLEGE, false).rgb, 0).dark_text);
  // On the panel each made-up team's letters are its own color.
  for (size_t i = 0; i < kMadeUpTeamCount; i++)
    CHECK_EQ(badge_text(kMadeUpTeams[i].rgb, kMadeUpTeams[i].alt), kMadeUpTeams[i].rgb);
  // One pass of the script is what the shot list is timed against.
  uint32_t total_ms = 0;
  for (size_t i = 0; i < kDemoStepCount; i++)
    total_ms += kDemoSteps[i].hold_ms;
  CHECK(total_ms == 52500);

  // Every NFL and college football team has its color (the demo plays only
  // those two), and the color table matches teams.h, where they come first.
  size_t football = 0;
  while (football < kTeamCount && (kTeams[football].league == League::NFL || kTeams[football].league == League::NCAA))
    football++;
  CHECK(kTeamColorCount == football);
  for (size_t t = 0; t < football && t < kTeamColorCount; t++)
    CHECK(kTeamColors[t].league == kTeams[t].league && kTeamColors[t].espn_id == kTeams[t].espn_id);
  CHECK(team_rgb(League::NFL, 6) == 0x002A5C);
  CHECK(team_rgb(League::NFL, 999999) == 0xFFFFFF);

  // The script: starts before kickoff, ends final with the home side ahead,
  // scores never go down, and the splashes fire along the way.
  CHECK(kDemoSteps[0].state == GameState::PRE);
  const DemoStep &last = kDemoSteps[kDemoStepCount - 1];
  CHECK(last.state == GameState::POST && last.us > last.them);
  GameSnapshot prev, cur;
  int touchdowns = 0, wins = 0;
  for (size_t i = 0; i < kDemoStepCount; i++) {
    if (i > 0) {
      CHECK(kDemoSteps[i].us >= kDemoSteps[i - 1].us && kDemoSteps[i].them >= kDemoSteps[i - 1].them);
    }
    cur = GameSnapshot{};
    cur.valid = true;
    cur.team_abbr = "HBR";
    cur.opp_abbr = "IRN";
    cur.state = kDemoSteps[i].state;
    cur.completed = cur.state == GameState::POST;
    cur.team_score = kDemoSteps[i].us;
    cur.opp_score = kDemoSteps[i].them;
    cur.team_winner = cur.completed && cur.team_score > cur.opp_score;
    if (i > 0) {
      Splash sp = decide_splash(prev, cur, true, false);
      if (sp.text.find("TOUCHDOWN") != std::string::npos)
        touchdowns++;
      if (sp.text == "HBR WINS!")
        wins++;
    }
    prev = cur;
  }
  CHECK(touchdowns == 4);
  CHECK(wins == 1);
}

static Final mkfinal(uint8_t league, int rank, int64_t kick, const char *abbr) {
  Final f;
  f.league = league;
  f.rank = (uint8_t) rank;
  f.kickoff_epoch = kick;
  f.away_abbr = abbr;
  return f;
}

// A time zone for a block, the way the panel's clock is set (recap.h LocalTm).
struct ZoneScope {
  explicit ZoneScope(const char *tz) {
    const char *was = getenv("TZ");
    this->had = was != nullptr;
    this->saved = this->had ? was : "";
    set(tz);
  }
  ~ZoneScope() { this->had ? set(this->saved.c_str()) : (unsetenv("TZ"), tzset()); }
  static void set(const char *tz) {
    setenv("TZ", tz, 1);
    tzset();
  }
  bool had{false};
  std::string saved;
};
static struct tm zone_tm(int64_t epoch) {
  time_t t = (time_t) epoch;
  struct tm out {};
  localtime_r(&t, &out);
  return out;
}
static const char *const kEasternTz = "EST5EDT,M3.2.0,M11.1.0";

// The finals rotation's walks through ESPN days, one league at a time.
static void test_recap_walk() {
  const int32_t mon = 20000;  // any ESPN day
  int32_t day = 0;

  // Back, on a Monday with no NFL final today: Sunday has 13, so the walk
  // reads Sunday and stops.
  RecapWalk back;
  CHECK(back.back_due(mon, 0, 0, day));
  CHECK_EQ(day, mon - 1);
  back.back_read(13);
  CHECK_EQ(back.step, RecapWalk::kDone);
  CHECK(!back.back_due(mon, 13, 0, day));  // done for today

  // The next day, with Sunday's 13 held: Monday was last read while it was
  // being played, so it is read again. Its one game makes one final, and
  // what is older was read after it was over: no more reads.
  CHECK(back.back_due(mon + 1, 14, 0, day) && day == mon);
  back.back_read(1);
  CHECK(!back.back_due(mon + 1, 14, 0, day));
  CHECK_EQ(back.step, RecapWalk::kDone);
  CHECK(!back.back_due(mon + 1, 14, 0, day));

  // An empty Sunday (a bye week), then Saturday has three, then Friday one:
  // four, enough.
  back = RecapWalk{};
  CHECK(back.back_due(mon, 0, 0, day) && day == mon - 1);
  back.back_read(0);
  CHECK(back.back_due(mon, 0, 0, day) && day == mon - 2);
  back.back_read(3);
  CHECK(back.back_due(mon, 3, 0, day) && day == mon - 3);
  back.back_read(4);
  CHECK(!back.back_due(mon, 4, 0, day));

  // Off from Monday night to Friday morning: Thursday, Wednesday and Tuesday
  // were never read, and Monday's late games ended in the dark. All four are
  // read, though six old finals are held; Sunday was read after it was over.
  back = RecapWalk{};
  CHECK(back.back_due(mon, 0, 0, day));
  back.back_read(6);
  for (int ago = 1; ago <= 4; ago++) {
    CHECK(back.back_due(mon + 4, 6, 0, day));
    CHECK_EQ(day, mon + 4 - ago);
    back.back_read(0);
  }
  CHECK(!back.back_due(mon + 4, 6, 0, day));
  // Or Thursday alone has enough.
  back = RecapWalk{};
  CHECK(back.back_due(mon, 0, 0, day));
  back.back_read(6);
  CHECK(back.back_due(mon + 4, 6, 0, day) && day == mon + 3);
  back.back_read(9);
  CHECK(!back.back_due(mon + 4, 15, 0, day));
  // Or today's scan does.
  back = RecapWalk{};
  CHECK(back.back_due(mon, 0, 0, day));
  back.back_read(6);
  CHECK(!back.back_due(mon + 4, 10, 4, day));

  // The day turns over while a day is being read, and that day has enough:
  // the new yesterday is still read.
  back = RecapWalk{};
  CHECK(back.back_due(mon, 0, 0, day) && day == mon - 1);
  back.back_read(6);
  CHECK(back.back_due(mon + 1, 6, 0, day) && day == mon);

  // A walk cut off by the end of the day starts again from the new
  // yesterday, and still reads every day it had not got to.
  back = RecapWalk{};
  CHECK(back.back_due(mon, 0, 0, day) && day == mon - 1);
  back.back_read(2);
  CHECK(back.back_due(mon + 1, 2, 0, day) && day == mon);
  back.back_read(0);
  CHECK(back.back_due(mon + 1, 2, 0, day) && day == mon - 1);
  back.back_read(2);
  CHECK(back.back_due(mon + 1, 2, 0, day) && day == mon - 2);

  // Live games with the rotation up, and Sunday's read failing every time:
  // a failed read leaves the walk where it was, so Sunday is due again after
  // the back-off. Before the rescan's wait is over the day goes; once it is
  // over (or a favorite's kickoff comes) the scan goes first, and the walk
  // is not asked.
  back = RecapWalk{};
  int asked = 0;
  auto sunday = [&] {
    asked++;
    return back.back_due(mon, 0, 0, day);
  };
  CHECK(recap_next_read(false, sunday) == RecapRead::kDay && day == mon - 1);
  CHECK(recap_next_read(false, sunday) == RecapRead::kDay && day == mon - 1);  // failed: the same day
  CHECK_EQ(asked, 2);
  const uint32_t rescan = 3u * 3600 * 1000, up_ms = 5000;
  CHECK(recap_next_read(live_rescan_due(up_ms + rescan, up_ms, rescan, false), sunday) == RecapRead::kScan);
  CHECK(recap_next_read(live_rescan_due(up_ms + 60000, up_ms, rescan, true), sunday) == RecapRead::kScan);
  CHECK_EQ(asked, 2);
  // With every day read, nothing until the rescan.
  back.back_read(4);
  CHECK(recap_next_read(false, sunday) == RecapRead::kWait);

  // Today's scan already had enough: no read at all.
  back = RecapWalk{};
  CHECK(!back.back_due(mon, 5, 5, day));
  CHECK_EQ(back.step, RecapWalk::kDone);

  // A week back with nothing: it stops after the six days recap_trim keeps,
  // stays stopped for the rest of the day, and walks again the next day.
  back = RecapWalk{};
  int reads = 0;
  while (back.back_due(mon, 0, 0, day)) {
    CHECK_EQ(day, mon - 1 - reads);
    back.back_read(0);
    reads++;
  }
  CHECK_EQ(reads, kRecapMaxDays - 1);
  CHECK(!back.back_due(mon, 0, 0, day));
  CHECK(back.back_due(mon + 1, 0, 0, day) && day == mon);

  // Forward, no game left today: tomorrow has none, the day after has a
  // kickoff at 7 PM. The walk stops there until that kickoff passes.
  const int64_t now = 1792000000, seven_pm = now + 2 * 86400;
  RecapWalk fwd;
  CHECK(fwd.fwd_due(mon, 0, now, day) && day == mon + 1);
  CHECK(fwd.fwd_read(mon, false));
  CHECK(fwd.fwd_due(mon, 0, now, day) && day == mon + 2);
  CHECK(fwd.fwd_read(mon, true));
  CHECK(!fwd.fwd_due(mon, seven_pm, now, day));
  CHECK(!fwd.fwd_due(mon + 1, seven_pm, now + 86400, day));  // a new day, kickoff still ahead
  // The kickoff passed: look again from the day it is now.
  CHECK(fwd.fwd_due(mon + 2, seven_pm, seven_pm + 60, day) && day == mon + 3);

  // A week ahead with no kickoff: it gives up, and tries again tomorrow,
  // not on every scan today.
  fwd = RecapWalk{};
  bool walking = true;
  int ahead = 0;
  while (walking && fwd.fwd_due(mon, 0, now, day)) {
    walking = fwd.fwd_read(mon, false);
    ahead++;
  }
  CHECK(!walking);
  CHECK_EQ(ahead, kRecapMaxDays);
  CHECK(!fwd.fwd_due(mon, 0, now + 3600, day));
  CHECK(fwd.fwd_due(mon + 1, 0, now + 86400, day) && day == mon + 2);
}

static void test_recap() {
  ZoneScope eastern(kEasternTz);
  const uint8_t NFL = (uint8_t) League::NFL, NCAA = (uint8_t) League::NCAA;
  // Finals ride along with the scan only when asked for
  std::string titles = slurp("fixtures/scoreboard_ncaa_conf_titles.json");
  LiveList live;
  FinalList finals;
  int64_t next = -1;
  CHECK(parse_live_games(titles, live, &next, &finals));
  CHECK_EQ(live.size(), (size_t) 0);
  CHECK_EQ(next, (int64_t) 0);
  CHECK_EQ(finals.size(), (size_t) 6);
  if (finals.size() == 6) {
    // Big Ten title: IU (away, #2) 13, OSU (home, #1) 10
    const Final &f = finals[0];
    CHECK_EQ(f.away_abbr, std::string("IU"));
    CHECK_EQ(f.away_id, (uint32_t) 84);
    CHECK_EQ(f.away_score, 13);
    CHECK_EQ(f.home_abbr, std::string("OSU"));
    CHECK_EQ(f.home_id, kOhioState);
    CHECK_EQ(f.home_score, 10);
    CHECK_EQ((int) f.rank, 1);
    CHECK_EQ((int) f.away_rank, 2);
    CHECK_EQ((int) f.home_rank, 1);
    CHECK_EQ(f.detail, std::string("Final"));
    CHECK_EQ(f.kickoff_epoch, parse_iso8601_z("2025-12-07T01:00Z"));
    CHECK(!f.away_color.empty());
    CHECK_EQ(finals[3].detail, std::string("Final/OT"));
    CHECK_EQ((int) finals[3].rank, 17);  // UVA #17, Duke unranked (99)
    CHECK_EQ((int) finals[3].away_rank, 99);
    CHECK_EQ((int) finals[3].home_rank, 17);
    CHECK_EQ((int) finals[4].rank, 99);  // neither ranked
    CHECK_EQ((int) finals[4].away_rank, 99);
    CHECK_EQ((int) finals[4].home_rank, 99);
    // The card: away side first like a broadcast, logos from the ids
    Final c = f;
    c.league = (uint8_t) League::NCAA;
    GameSnapshot g = final_snapshot(c);
    CHECK(g.valid);
    CHECK(g.state == GameState::POST);
    CHECK_EQ(g.team_abbr, std::string("IU"));
    CHECK_EQ(g.opp_score, 10);
    // Each side's rank rides along to its logo, as on the live board
    CHECK_EQ((int) g.team_rank, 2);
    CHECK_EQ((int) g.opp_rank, 1);
    GameSnapshot uva = final_snapshot(finals[3]);
    CHECK_EQ((int) uva.team_rank, 99);
    CHECK_EQ((int) uva.opp_rank, 17);
    CHECK_EQ(g.team_logo, team_logo_url(League::NCAA, 84, "IU"));
    CHECK_EQ(g.opp_logo, team_logo_url(League::NCAA, kOhioState, "OSU"));
    CHECK_EQ(status_text(g, TickerOptions{}, "").substr(0, 5), std::string("Final"));
  }
  // Postponed and canceled games are "post" but not completed: no card
  std::string mixed = R"({"events":[)"
                      R"({"id":"1","date":"2026-10-10T16:00Z","status":{"type":{"state":"post","completed":false,"shortDetail":"Postponed"}},"competitions":[{"competitors":[{"id":"1","homeAway":"home","score":"0","team":{"abbreviation":"AAA"}},{"id":"2","homeAway":"away","score":"0","team":{"abbreviation":"BBB"}}]}]},)"
                      R"({"id":"2","date":"2026-10-10T19:30Z","status":{"type":{"state":"post","completed":true,"shortDetail":"Final"}},"competitions":[{"competitors":[{"id":"3","homeAway":"home","score":"21","team":{"abbreviation":"CCC"}},{"id":"4","homeAway":"away","score":"24","team":{"abbreviation":"DDD"}}]}]}]})";
  finals.clear();
  CHECK(parse_live_games(mixed, live, nullptr, &finals));
  CHECK_EQ(finals.size(), (size_t) 1);
  if (finals.size() == 1) {
    CHECK_EQ(finals[0].away_abbr, std::string("DDD"));
    CHECK_EQ(finals[0].away_score, 24);
    CHECK_EQ((int) finals[0].rank, 99);
  }
  // Without the finals list nothing changes for the plain scan
  CHECK(parse_live_games(mixed, live, &next));
  CHECK_EQ(live.size(), (size_t) 0);

  // Days, Eastern like scan_url()
  int32_t sat = espn_day(parse_iso8601_z("2025-12-06T21:00Z"), NCAA);
  CHECK_EQ(espn_day(parse_iso8601_z("2025-12-07T01:00Z"), NCAA), sat);  // 8 PM Eastern Saturday
  // 1 AM Eastern, a 10:30 PM West Coast kickoff still on: still Saturday's
  // scoreboard, which is the only one that lists it. 5 AM is Sunday.
  CHECK_EQ(espn_day(parse_iso8601_z("2025-12-07T06:00Z"), NCAA), sat);
  CHECK_EQ(espn_day(parse_iso8601_z("2025-12-07T10:00Z"), NCAA), sat + 1);
  CHECK(scan_url(League::NCAA, espn_day_epoch(sat)).find("dates=20251206") != std::string::npos);
  CHECK_EQ(recap_day_word(sat, sat), std::string("Today's"));
  CHECK_EQ(recap_day_word(sat, sat + 1), std::string("Yesterday's"));
  CHECK_EQ(recap_day_word(sat, sat + 2), std::string("Saturday's"));
  CHECK_EQ(recap_day_word(sat - 1, sat + 2), std::string("Friday's"));
  RecapDay hd;
  hd.league = NCAA;
  hd.day = sat;
  CHECK_EQ(recap_header(hd, espn_day_epoch(sat + 2), zone_tm), std::string("Saturday's college scores"));
  hd.league = NFL;
  CHECK_EQ(recap_header(hd, espn_day_epoch(sat), zone_tm), std::string("Today's NFL scores"));

  // recap_stable_sort keeps ties in order: the host's std::stable_sort is
  // the reference, on lists with many equal keys, from empty to a big day.
  {
    uint32_t seed = 12345;
    for (int n = 0; n <= 150; n += (n < 10 ? 1 : 7)) {
      std::vector<std::pair<int, int>> a;
      for (int i = 0; i < n; i++) {
        seed = seed * 1103515245u + 12345u;
        a.push_back({(int) ((seed >> 16) % 6), i});  // key 0 to 5, then where it started
      }
      auto by_key = [](const std::pair<int, int> &x, const std::pair<int, int> &y) { return x.first < y.first; };
      std::vector<std::pair<int, int>> want = a;
      std::stable_sort(want.begin(), want.end(), by_key);
      recap_stable_sort(a.begin(), a.end(), by_key);
      CHECK(a == want);
    }
  }

  // Merge: newest day first, ranked games first, a rescan replaces the day
  RecapDays days;
  RecapDay d1;
  d1.league = NCAA;
  d1.day = sat;
  d1.finals = {mkfinal(NCAA, 99, 100, "U1"), mkfinal(NCAA, 5, 200, "R5"), mkfinal(NCAA, 2, 300, "R2"),
               mkfinal(NCAA, 99, 50, "U0")};
  recap_merge(days, d1);
  CHECK_EQ(days.size(), (size_t) 1);
  if (days.size() == 1 && days[0].finals.size() == 4) {
    CHECK_EQ(days[0].finals[0].away_abbr, std::string("R2"));
    CHECK_EQ(days[0].finals[1].away_abbr, std::string("R5"));
    CHECK_EQ(days[0].finals[2].away_abbr, std::string("U0"));
    CHECK_EQ(days[0].finals[3].away_abbr, std::string("U1"));
  }
  RecapDay n1;
  n1.league = NFL;
  n1.day = sat + 2;  // Monday night
  n1.finals = {mkfinal(NFL, 99, 400, "MNF")};
  recap_merge(days, n1);
  RecapDay n0;
  n0.league = NFL;
  n0.day = sat + 1;  // Sunday
  for (int i = 0; i < 13; i++)
    n0.finals.push_back(mkfinal(NFL, 99, 300 + i, "SUN"));
  recap_merge(days, n0);
  CHECK_EQ(days.size(), (size_t) 3);
  if (days.size() == 3) {
    CHECK_EQ(days[0].day, sat + 2);
    CHECK_EQ(days[1].day, sat + 1);
    CHECK_EQ(days[2].day, sat);
  }
  RecapDay again = n1;
  again.finals.push_back(mkfinal(NFL, 99, 500, "MNF2"));
  recap_merge(days, again);
  CHECK_EQ(days.size(), (size_t) 3);
  CHECK_EQ(days[0].finals.size(), (size_t) 2);
  RecapDay empty;
  empty.league = NFL;
  empty.day = sat + 3;
  recap_merge(days, empty);
  CHECK_EQ(days.size(), (size_t) 3);  // an empty day is not stored
  CHECK_EQ(recap_count(days, NFL), (size_t) 15);
  CHECK_EQ(recap_count(days, NCAA), (size_t) 4);

  // Dropping a league takes all its days and leaves the rest in order.
  RecapDays dropped = days;
  recap_drop(dropped, league_bit(League::NCAA));
  CHECK_EQ(dropped.size(), (size_t) 2);
  CHECK_EQ(recap_count(dropped, NCAA), (size_t) 0);
  CHECK_EQ(recap_count(dropped, NFL), (size_t) 15);
  CHECK(dropped[0].day > dropped[1].day);
  recap_drop(dropped, league_bit(League::MCBB));
  CHECK_EQ(dropped.size(), (size_t) 2);
  recap_drop(dropped, league_bit(League::NFL));
  CHECK(dropped.empty());

  // Automatic's Top 25 finals for both, then men's picked by hand, then
  // women's added: the women's days go at the first pick, or they would come
  // back as all of Division I's.
  RecapDays slate_days(2);
  slate_days[0].league = (uint8_t) League::MCBB;
  slate_days[1].league = (uint8_t) League::WCBB;
  recap_drop(slate_days, recap_slate_leagues({League::NFL, League::MCBB}));
  CHECK(slate_days.empty());
  CHECK(recap_slate_leagues({League::NFL, League::NCAA}) == 0);

  // Trim: Monday's 2 are short of 4, so Sunday stays; a new NFL day with 4
  // pushes both out. Anything a week old goes.
  recap_trim(days, espn_day_epoch(sat + 3));
  CHECK_EQ(days.size(), (size_t) 3);
  RecapDay thu;
  thu.league = NFL;
  thu.day = sat + 5;
  for (int i = 0; i < 4; i++)
    thu.finals.push_back(mkfinal(NFL, 99, 600 + i, "THU"));
  recap_merge(days, thu);
  recap_trim(days, espn_day_epoch(sat + 5));
  CHECK_EQ(recap_count(days, NFL), (size_t) 4);
  CHECK_EQ(recap_count(days, NCAA), (size_t) 4);
  recap_trim(days, espn_day_epoch(sat + 7));
  CHECK_EQ(recap_count(days, NCAA), (size_t) 0);
  CHECK_EQ(recap_count(days, NFL), (size_t) 4);

  // Cards: header, finals, then the next kickoff. The cap is split between
  // the leagues that have finals.
  RecapDays two;
  RecapDay c;
  c.league = NCAA;
  c.day = sat;
  for (int i = 0; i < 30; i++)
    c.finals.push_back(mkfinal(NCAA, 99, i, "C"));
  recap_merge(two, c);
  CHECK_EQ(two[0].finals.size(), (size_t) 22);  // a day keeps what one loop can show
  const LeagueMask pro = league_bit(League::NFL), ncaa = league_bit(League::NCAA), both = pro | ncaa;
  RecapCards cards = recap_cards(two, both, true, 0, zone_tm);
  CHECK_EQ(cards.size(), (size_t) (1 + 22 + 1));
  CHECK(cards.front().kind == RecapKind::HEADER);
  CHECK(cards[1].kind == RecapKind::FINAL);
  CHECK(cards.back().kind == RecapKind::NEXT);
  RecapDay mon;
  mon.league = NFL;
  mon.day = sat + 2;
  mon.finals = {mkfinal(NFL, 99, 1, "N")};
  RecapDay sun;
  sun.league = NFL;
  sun.day = sat + 1;
  for (int i = 0; i < 13; i++)
    sun.finals.push_back(mkfinal(NFL, 99, i, "N"));
  recap_merge(two, mon);
  recap_merge(two, sun);
  cards = recap_cards(two, both, false, 0, zone_tm);
  size_t headers = 0, nfl = 0, college = 0;
  for (const auto &k : cards) {
    if (k.kind == RecapKind::HEADER)
      headers++;
    else if (k.kind == RecapKind::FINAL)
      (two[k.day].league == NFL ? nfl : college)++;
  }
  CHECK_EQ(headers, (size_t) 3);
  CHECK_EQ(nfl, (size_t) 11);
  CHECK_EQ(college, (size_t) 11);
  CHECK(cards.back().kind == RecapKind::FINAL);
  // A league the mode does not read gets no cards, and the other one the
  // whole cap
  cards = recap_cards(two, pro, false, 0, zone_tm);
  CHECK_EQ(cards.size(), (size_t) (2 + 14));
  for (const auto &k : cards)
    CHECK_EQ((int) two[k.day].league, (int) NFL);
  CHECK_EQ(recap_cards(two, ncaa, false, 0, zone_tm).size(), (size_t) 23);
  CHECK_EQ(recap_cards({}, both, true, 0, zone_tm).size(), (size_t) 1);
  CHECK_EQ(recap_cards({}, both, false, 0, zone_tm).size(), (size_t) 0);
  CHECK_EQ(recap_card_ms(RecapKind::FINAL), (uint32_t) 7000);
}

static Pending mkpending(uint8_t league, int rank, int64_t kick, const char *abbr) {
  Pending p;
  p.league = league;
  p.rank = (uint8_t) rank;
  p.kickoff_epoch = kick;
  p.away_abbr = abbr;
  p.home_abbr = "HOM";
  return p;
}

static bool sorted_by_kickoff(const PendingList &v) {
  for (size_t i = 1; i < v.size(); i++)
    if (v[i - 1].kickoff_epoch > v[i].kickoff_epoch)
      return false;
  return true;
}

// The rotation's day words are the panel's own.
// ESPN's day turns over at 4 AM Eastern: 11 PM in Hawaii, 9 AM in London.
static void test_recap_day_words() {
  const uint8_t NFL = (uint8_t) League::NFL, NCAA = (uint8_t) League::NCAA, NBA = (uint8_t) League::NBA;
  auto at = [](const char *iso) { return parse_iso8601_z(iso); };
  auto day_of = [](uint8_t league, const std::vector<int64_t> &kicks) {
    RecapDay d;
    d.league = league;
    d.day = kicks.empty() ? 0 : espn_day(kicks[0], league);
    for (int64_t k : kicks)
      d.finals.push_back(mkfinal(league, 99, k, "F"));
    return d;
  };
  auto ticker = [](const Pending &p, int64_t now) {
    return recap_later_ticker(p, recap_later_header(p, now, zone_tm), kickoff_label(zone_tm(p.kickoff_epoch), zone_tm(now)));
  };
  {
    // Hawaii, Saturday 11:30 PM: Sunday's 1 PM Eastern games are at 8 AM
    // tomorrow, and this morning's college games are still today's.
    ZoneScope hawaii("HST10");
    const int64_t now = at("2026-11-15T09:30Z");
    RecapDays days;
    recap_absorb(days, {}, {mkpending(NFL, 99, at("2026-11-15T18:00Z"), "NYG")}, 0, now);
    CHECK_EQ(days.size(), (size_t) 1);
    RecapCards cards = recap_cards(days, league_bit(League::NFL), false, now, zone_tm);
    CHECK_EQ(cards.size(), (size_t) 2);
    CHECK(cards[0].kind == RecapKind::LATER_HEADER);
    const Pending &p = days[cards[0].day].later[cards[0].final];
    CHECK_EQ(std::string(recap_later_header(p, now, zone_tm)), std::string("Tomorrow"));
    CHECK_EQ(ticker(p, now), std::string("Tomorrow's NFL games | Tomorrow 8:00 AM"));
    CHECK_EQ(recap_header(day_of(NCAA, {at("2026-11-14T17:00Z"), at("2026-11-14T20:30Z")}), now, zone_tm),
             std::string("Today's college scores"));
    // Past midnight the same card says today.
    CHECK_EQ(ticker(p, now + 3600), std::string("Later today's NFL games | Today 8:00 AM"));
  }
  {
    // London, Wednesday 8 PM: a 5 PM Eastern game is at 10 tonight, the 7 PM
    // ones are at midnight. A card for each day.
    ZoneScope london("GMT0BST,M3.5.0/1,M10.5.0");
    const int64_t now = at("2026-11-18T20:00Z"), midnight = at("2026-11-19T00:00Z");
    RecapDays days;
    recap_absorb(days, {}, {mkpending(NBA, 99, at("2026-11-18T22:00Z"), "BOS"), mkpending(NBA, 99, midnight, "NY"),
                            mkpending(NBA, 99, midnight + 1800, "CHI")}, 0, now);
    RecapCards cards = recap_cards(days, league_bit(NBA), false, now, zone_tm);
    CHECK_EQ(cards.size(), (size_t) 5);
    std::string shown;
    for (const auto &c : cards) {
      const Pending &p = days[c.day].later[c.final];
      shown += c.kind == RecapKind::LATER_HEADER ? std::string("[") + recap_later_header(p, now, zone_tm) + "] "
                                                 : p.away_abbr + " ";
    }
    CHECK_EQ(shown, std::string("[Later today] BOS [Tomorrow] NY CHI "));
    CHECK_EQ(ticker(days[cards[1].day].later[cards[1].final], now),
             std::string("Later today's NBA games | Today 10:00 PM"));
    CHECK_EQ(ticker(days[cards[3].day].later[cards[3].final], now),
             std::string("Tomorrow's NBA games | Tomorrow 12:00 AM"));
    // Thursday morning, before and after ESPN's day turns over at 9: last
    // night's games, though they started after midnight.
    const RecapDay night = day_of(NBA, {midnight, midnight + 1800});
    CHECK_EQ(recap_header(night, at("2026-11-19T08:00Z"), zone_tm), std::string("Yesterday's NBA scores"));
    CHECK_EQ(recap_header(night, at("2026-11-19T10:00Z"), zone_tm), std::string("Yesterday's NBA scores"));
    CHECK_EQ(recap_final_text(night.finals[0], at("2026-11-19T08:00Z"), zone_tm), std::string("Yesterday's NBA scores"));
    CHECK_EQ(recap_header(night, at("2026-11-20T08:00Z"), zone_tm), std::string("Wednesday's NBA scores"));
  }
  {
    // Chicago, 12:30 AM Wednesday: tonight's 9 PM game is today's until 4 AM.
    ZoneScope chicago("CST6CDT,M3.2.0,M11.1.0");
    const RecapDay night = day_of(NBA, {at("2026-11-18T03:00Z")});
    CHECK_EQ(recap_header(night, at("2026-11-18T06:30Z"), zone_tm), std::string("Today's NBA scores"));
    CHECK_EQ(recap_header(night, at("2026-11-18T13:00Z"), zone_tm), std::string("Yesterday's NBA scores"));
  }
  {
    // Sydney in October (UTC+11), Sunday 6 PM: a noon Eastern game on
    // Saturday was on at 3 AM, Saturday night to an owner, and a 7:30 PM one
    // at 10:30 AM Sunday. The header goes with most of them, each final's
    // ticker with its own.
    ZoneScope sydney("AEST-10AEDT,M10.1.0,M4.1.0/3");
    const int64_t now = at("2026-10-18T07:00Z"), early = at("2026-10-17T16:00Z"), late = at("2026-10-17T23:30Z");
    const RecapDay sunday = day_of(NFL, {early, early, late});
    CHECK_EQ(recap_header(sunday, now, zone_tm), std::string("Yesterday's NFL scores"));
    CHECK_EQ(recap_final_text(sunday.finals[2], now, zone_tm), std::string("Today's NFL scores"));
    CHECK_EQ(recap_header(day_of(NFL, {early, late}), now, zone_tm), std::string("Today's NFL scores"));
    // Only the finals under the header count: with room for the two ranked
    // ones, both at 10:30 AM, the five unranked early ones don't.
    RecapDays days;
    FinalList finals;
    for (int i = 0; i < 5; i++)
      finals.push_back(mkfinal(NCAA, 99, early, "U"));
    finals.push_back(mkfinal(NCAA, 3, late, "R"));
    finals.push_back(mkfinal(NCAA, 8, late, "Q"));
    recap_absorb(days, finals, {}, 0, now);
    CHECK_EQ(days.size(), (size_t) 1);
    for (size_t cap : {(size_t) 2, (size_t) 22}) {
      const RecapCards cards = recap_cards(days, league_bit(League::NCAA), false, now, zone_tm, cap);
      CHECK_EQ(cards.size(), 1 + std::min(cap, (size_t) 7));
      CHECK(cards[0].kind == RecapKind::HEADER);
      CHECK_EQ(recap_header(days[0], now, zone_tm, cards[0].final),
               std::string(cap == 2 ? "Today's college scores" : "Yesterday's college scores"));
    }
  }
  {
    // The morning the clocks go forward and back, Chicago: Saturday night's
    // finals are today's at 3:30 AM and yesterday's at 4:30 AM.
    ZoneScope chicago("CST6CDT,M3.2.0,M11.1.0");
    const RecapDay spring = day_of(NBA, {at("2027-03-14T01:00Z")}), fall = day_of(NBA, {at("2026-11-01T00:00Z")});
    CHECK_EQ(recap_header(spring, at("2027-03-14T08:30Z"), zone_tm), std::string("Today's NBA scores"));
    CHECK_EQ(recap_header(spring, at("2027-03-14T09:30Z"), zone_tm), std::string("Yesterday's NBA scores"));
    CHECK_EQ(recap_header(fall, at("2026-11-01T09:30Z"), zone_tm), std::string("Today's NBA scores"));
    CHECK_EQ(recap_header(fall, at("2026-11-01T10:30Z"), zone_tm), std::string("Yesterday's NBA scores"));
  }
  {
    // New York, Friday 7 PM: a 7 PM game in Hawaii is at midnight.
    ZoneScope eastern(kEasternTz);
    const int64_t now = at("2026-11-28T00:00Z");
    const Pending late = mkpending(NCAA, 99, at("2026-11-28T05:00Z"), "UNLV");
    CHECK_EQ(ticker(late, now), std::string("Tomorrow's college games | Tomorrow 12:00 AM"));
  }
}

// The rotation's later-today cards (card 160) and finals for every league.
static void test_later_today() {
  ZoneScope eastern(kEasternTz);
  const uint8_t NFL = (uint8_t) League::NFL, NCAA = (uint8_t) League::NCAA, NBA = (uint8_t) League::NBA,
                NHL = (uint8_t) League::NHL, MLB = (uint8_t) League::MLB, MCBB = (uint8_t) League::MCBB;
  const uint32_t lo = 2 * 60 * 1000, hi = 3 * 3600 * 1000;

  // NHL, 10/9: four games to come, in kickoff order, with what a card needs
  std::string nhl_day = slurp("fixtures/day_nhl_20261009.json");
  LiveList live;
  FinalList finals;
  PendingList nhl;
  int64_t next = -1;
  CHECK(parse_live_games(nhl_day, live, &next, &finals, &nhl));
  CHECK_EQ(live.size(), (size_t) 0);
  CHECK_EQ(finals.size(), (size_t) 0);
  CHECK_EQ(nhl.size(), (size_t) 4);
  CHECK(sorted_by_kickoff(nhl));
  if (nhl.size() == 4) {
    CHECK_EQ(nhl[0].event_id, std::string("401892465"));
    CHECK_EQ(nhl[0].away_abbr, std::string("SEA"));
    CHECK_EQ(nhl[0].home_abbr, std::string("DET"));
    CHECK_EQ(nhl[0].away_id, (uint32_t) 124292);
    CHECK(nhl[0].home_id != 0);
    CHECK_EQ(nhl[0].away_record, std::string("2-2-0"));
    CHECK(!nhl[0].home_record.empty());
    CHECK_EQ(nhl[0].away_color, std::string("000d33"));
    CHECK(!nhl[0].home_color.empty());
    CHECK_EQ(nhl[0].tv, std::string("ESPN+"));
    CHECK_EQ((int) nhl[0].rank, 99);
    CHECK_EQ(nhl[0].kickoff_epoch, parse_iso8601_z("2026-10-09T23:00Z"));
    CHECK_EQ(nhl[1].away_abbr, std::string("NYR"));
    CHECK_EQ(nhl[1].tv, std::string("NHL Net"));
    CHECK_EQ(nhl[3].away_abbr, std::string("ANA"));
    CHECK_EQ(nhl[3].kickoff_epoch, parse_iso8601_z("2026-10-10T00:00Z"));
    // The rescan is unchanged: it still waits for the first of them
    CHECK_EQ(next, nhl[0].kickoff_epoch);
    int64_t five_pm = parse_iso8601_z("2026-10-09T21:00Z");
    CHECK_EQ(rescan_ms(five_pm, next, lo, hi), (uint32_t) ((nhl[0].kickoff_epoch - five_pm) * 1000));
    CHECK_EQ(rescan_ms(five_pm, next, lo, hi), (uint32_t) 2 * 3600 * 1000);
    // The card: away side first, logos from the ids, the league's sport
    Pending p = nhl[0];
    p.league = NHL;
    GameSnapshot g = pending_snapshot(p);
    CHECK(g.valid);
    CHECK(g.state == GameState::PRE);
    CHECK(g.sport == Sport::HOCKEY);
    CHECK_EQ(g.team_abbr, std::string("SEA"));
    CHECK_EQ(g.opp_abbr, std::string("DET"));
    CHECK_EQ(g.kickoff_epoch, p.kickoff_epoch);
    CHECK_EQ(g.tv, std::string("ESPN+"));
    CHECK_EQ((int) g.team_rank, 99);  // no AP poll in hockey
    CHECK_EQ((int) g.opp_rank, 99);
    CHECK_EQ(g.team_logo, team_logo_url(League::NHL, 124292, "SEA"));
    CHECK_EQ(g.opp_logo, team_logo_url(League::NHL, p.home_id, "DET"));
  }
  // Without the list the scan's wait is the same
  next = -1;
  CHECK(parse_live_games(nhl_day, live, &next));
  CHECK_EQ(next, parse_iso8601_z("2026-10-09T23:00Z"));

  // MLB, 10/12: the live game is not one to come; the one after it is
  std::string mlb_day = slurp("fixtures/day_mlb_20261012.json");
  PendingList mlb;
  live.clear();
  CHECK(parse_live_games(mlb_day, live, &next, &finals, &mlb));
  CHECK_EQ(live.size(), (size_t) 1);
  CHECK_EQ(mlb.size(), (size_t) 1);
  if (mlb.size() == 1 && live.size() == 1) {
    CHECK_EQ(live[0].event_id, std::string("401908031"));
    CHECK_EQ(mlb[0].event_id, std::string("401908023"));
    CHECK_EQ(mlb[0].away_abbr, std::string("CLE"));
    CHECK_EQ(mlb[0].home_abbr, std::string("TB"));
    CHECK_EQ(mlb[0].tv, std::string("TBS"));
    CHECK_EQ(next, mlb[0].kickoff_epoch);
    int64_t two_pm = parse_iso8601_z("2026-10-12T18:00Z");
    CHECK_EQ(rescan_ms(two_pm, next, lo, hi), hi);  // six hours out: the cap
  }

  // NBA, 10/15: two to come, one with no TV listed
  std::string nba_day = slurp("fixtures/day_nba_20261015.json");
  PendingList nba;
  live.clear();
  CHECK(parse_live_games(nba_day, live, &next, nullptr, &nba));
  CHECK_EQ(nba.size(), (size_t) 2);
  if (nba.size() == 2) {
    CHECK_EQ(nba[0].away_abbr, std::string("TOR"));
    CHECK_EQ(nba[0].home_abbr, std::string("NY"));
    CHECK_EQ(nba[0].tv, std::string(""));
    CHECK_EQ(nba[1].away_abbr, std::string("OKC"));
    CHECK_EQ(nba[1].tv, std::string("NBA TV"));
    CHECK_EQ(nba[1].kickoff_epoch, parse_iso8601_z("2026-10-16T00:30Z"));
    CHECK_EQ(next, nba[0].kickoff_epoch);
    // Before TOR at NY the walk forward waits for it
    int64_t six_pm = parse_iso8601_z("2026-10-15T23:00Z");
    CHECK_EQ(recap_scan_next(next, nba, six_pm), nba[0].kickoff_epoch);
    // 6:35 PM Central, ESPN still showing TOR at NY to come: OKC at HOU is
    // still ahead, so no read for tomorrow (bench, 10/15). The rescan's
    // floor while ESPN lags is unchanged.
    int64_t lagging = parse_iso8601_z("2026-10-15T23:35Z");
    CHECK_EQ(recap_scan_next(next, nba, lagging), nba[1].kickoff_epoch);
    CHECK_EQ(rescan_ms(lagging, next, lo, hi), lo);
    // Both kickoffs past: nothing left today, so the walk may look ahead
    CHECK_EQ(recap_scan_next(next, nba, parse_iso8601_z("2026-10-16T00:35Z")), (int64_t) 0);
    CHECK_EQ(recap_scan_next(0, {}, lagging), (int64_t) 0);
  }

  // NFL week 1, sixteen to come: only the first eight are kept, ties in
  // ESPN's order
  std::string nfl_week = slurp("fixtures/scoreboard_nfl.json");
  PendingList nfl;
  CHECK(parse_live_games(nfl_week, live, &next, nullptr, &nfl));
  CHECK_EQ(nfl.size(), kPendingKeep);
  CHECK(sorted_by_kickoff(nfl));
  if (nfl.size() == kPendingKeep) {
    CHECK_EQ(nfl[0].away_abbr, std::string("NE"));
    CHECK_EQ(nfl[1].away_abbr, std::string("SF"));
    CHECK_EQ(nfl[2].away_abbr, std::string("TB"));
    CHECK_EQ(nfl[7].away_abbr, std::string("CHI"));
    CHECK_EQ(nfl[7].kickoff_epoch, parse_iso8601_z("2026-09-13T17:00Z"));
    CHECK_EQ(next, nfl[0].kickoff_epoch);
  }

  // College, a Saturday with 36 to come: the ranked ones are kept first,
  // and none of them is a game on now or a final. The rescan still waits
  // for the earliest kickoff, ranked or not.
  std::string ncaa = slurp("fixtures/scoreboard_ncaa_live.json");
  PendingList college;
  live.clear();
  finals.clear();
  CHECK(parse_live_games(ncaa, live, &next, &finals, &college));
  CHECK_EQ(college.size(), kPendingKeep);
  CHECK_EQ(next, parse_iso8601_z("2026-09-05T23:00Z"));
  for (size_t i = 0; i < college.size(); i++) {
    CHECK(college[i].rank < 99);
    if (i > 0)
      CHECK(!pending_before(college[i], college[i - 1]));
    for (const auto &l : live)
      CHECK(l.event_id != college[i].event_id);
    CHECK(college[i].event_id != kPostEvent);
  }
  if (college.size() == kPendingKeep) {
    CHECK_EQ(college[0].away_abbr, std::string("WIS"));
    CHECK_EQ((int) college[0].rank, 4);
    CHECK_EQ((int) college[7].rank, 17);
    // Each side keeps its own rank for the card: WIS at #4 ND, #24 LOU at #9 MISS
    CHECK_EQ((int) college[0].away_rank, 99);
    CHECK_EQ((int) college[0].home_rank, 4);
    GameSnapshot nd = pending_snapshot(college[0]);
    CHECK_EQ((int) nd.team_rank, 99);
    CHECK_EQ((int) nd.opp_rank, 4);
    const Pending *lou = nullptr;
    for (const auto &p : college)
      if (p.away_abbr == "LOU")
        lou = &p;
    CHECK(lou != nullptr);
    if (lou != nullptr) {
      CHECK_EQ((int) lou->rank, 9);
      GameSnapshot g = pending_snapshot(*lou);
      CHECK_EQ((int) g.team_rank, 24);
      CHECK_EQ((int) g.opp_rank, 9);
    }
  }

  // TBD, postponed and canceled games are not to come; a live game and a
  // final are not either
  std::string mixed = R"({"events":[)"
                      R"({"id":"1","date":"2026-10-24T04:00Z","status":{"type":{"state":"pre"}},"competitions":[{"timeValid":false,"competitors":[{"id":"1","homeAway":"home","team":{"abbreviation":"AAA"}},{"id":"2","homeAway":"away","team":{"abbreviation":"BBB"}}]}]},)"
                      R"({"id":"2","date":"2026-10-24T16:00Z","status":{"type":{"state":"post","completed":false,"shortDetail":"Postponed"}},"competitions":[{"timeValid":true,"competitors":[{"id":"3","homeAway":"home","team":{"abbreviation":"CCC"}},{"id":"4","homeAway":"away","team":{"abbreviation":"DDD"}}]}]},)"
                      R"({"id":"3","date":"2026-10-24T17:00Z","status":{"type":{"state":"post","completed":false,"shortDetail":"Canceled"}},"competitions":[{"timeValid":true,"competitors":[{"id":"5","homeAway":"home","team":{"abbreviation":"EEE"}},{"id":"6","homeAway":"away","team":{"abbreviation":"FFF"}}]}]},)"
                      R"({"id":"4","date":"2026-10-24T19:30Z","status":{"type":{"state":"pre"}},"competitions":[{"timeValid":true,"competitors":[{"id":"7","homeAway":"home","team":{"abbreviation":"GGG"}},{"id":"8","homeAway":"away","team":{"abbreviation":"HHH"}}],"broadcasts":[{"names":["ESPN","ABC"]}]}]},)"
                      R"({"id":"5","date":"2026-10-24T18:00Z","status":{"type":{"state":"in"}},"competitions":[{"timeValid":true,"competitors":[{"id":"9","homeAway":"home","team":{"abbreviation":"III"}},{"id":"10","homeAway":"away","team":{"abbreviation":"JJJ"}}]}]},)"
                      R"({"id":"6","date":"2026-10-24T15:00Z","status":{"type":{"state":"post","completed":true,"shortDetail":"Final"}},"competitions":[{"timeValid":true,"competitors":[{"id":"11","homeAway":"home","score":"3","team":{"abbreviation":"KKK"}},{"id":"12","homeAway":"away","score":"1","team":{"abbreviation":"LLL"}}]}]}]})";
  PendingList one;
  live.clear();
  finals.clear();
  CHECK(parse_live_games(mixed, live, &next, &finals, &one));
  CHECK_EQ(one.size(), (size_t) 1);
  CHECK_EQ(live.size(), (size_t) 1);
  CHECK_EQ(finals.size(), (size_t) 1);
  if (one.size() == 1) {
    CHECK_EQ(one[0].event_id, std::string("4"));
    CHECK_EQ(one[0].away_abbr, std::string("HHH"));
    CHECK_EQ(one[0].away_id, (uint32_t) 8);
    CHECK_EQ(one[0].tv, std::string("ESPN"));
    CHECK_EQ(next, one[0].kickoff_epoch);
  }

  // Days per sport. Thursday 10/15 2026, Eastern daylight time: at 1 AM and
  // 4 AM Friday no league has turned over (a West Coast game ending then is
  // still Thursday's, football included); by 5 AM all of them have.
  int64_t noon = parse_iso8601_z("2026-10-15T16:00Z");
  int64_t one_am = parse_iso8601_z("2026-10-16T05:00Z");
  int64_t four_am = parse_iso8601_z("2026-10-16T08:00Z");
  int64_t five_am = parse_iso8601_z("2026-10-16T09:00Z");
  for (const auto &info : kLeagues) {
    uint8_t l = (uint8_t) info.league;
    int32_t thu = espn_day(noon, l);
    CHECK_EQ(espn_day(espn_day_epoch(thu), l), thu);
    CHECK_EQ(espn_day(one_am, l), thu);
    CHECK_EQ(espn_day(four_am, l), thu);
    CHECK_EQ(espn_day(five_am, l), thu + 1);
    // The same day the scan reads at that moment
    CHECK(scan_url(info.league, one_am).find("dates=20261015") != std::string::npos);
    CHECK(scan_url(info.league, five_am).find("dates=20261016") != std::string::npos);
  }
  const int32_t thu = espn_day(noon, NBA);
  CHECK_EQ(espn_day(noon, NFL), thu);

  // Header words per league, each in its own day
  CHECK_EQ(std::string(recap_league_word(NFL)), std::string("NFL"));
  CHECK_EQ(std::string(recap_league_word(NCAA)), std::string("college"));
  CHECK_EQ(std::string(recap_league_word(NBA)), std::string("NBA"));
  CHECK_EQ(std::string(recap_league_word(NHL)), std::string("NHL"));
  CHECK_EQ(std::string(recap_league_word(MLB)), std::string("MLB"));
  CHECK_EQ(std::string(recap_league_word((uint8_t) League::WNBA)), std::string("WNBA"));
  CHECK_EQ(std::string(recap_league_word((uint8_t) League::MLS)), std::string("MLS"));
  CHECK_EQ(std::string(recap_league_word((uint8_t) League::EPL)), std::string("EPL"));
  CHECK_EQ(std::string(recap_league_word(MCBB)), std::string("NCAAM"));
  RecapDay hd;
  hd.league = NHL;
  hd.day = thu - 1;
  CHECK_EQ(recap_header(hd, noon, zone_tm), std::string("Yesterday's NHL scores"));
  hd.league = MLB;
  hd.day = thu - 5;
  CHECK_EQ(recap_header(hd, noon, zone_tm), std::string("Saturday's MLB scores"));
  // At 1 AM Friday a late NBA final is still today's, and so is a late
  // college game's; by 5 AM both are yesterday's
  hd.league = NBA;
  hd.day = thu;
  CHECK_EQ(recap_header(hd, one_am, zone_tm), std::string("Today's NBA scores"));
  hd.league = NCAA;
  CHECK_EQ(recap_header(hd, one_am, zone_tm), std::string("Today's college scores"));
  CHECK_EQ(recap_header(hd, five_am, zone_tm), std::string("Yesterday's college scores"));
  Pending tv = mkpending(NHL, 99, 0, "BOS");
  tv.tv = "ESPN+";
  CHECK_EQ(recap_later_ticker(tv, "Later today", "Today 7:00 PM"), std::string("Later today's NHL games | Today 7:00 PM | ESPN+"));
  tv.tv.clear();
  CHECK_EQ(recap_later_ticker(tv, "Later today", "Today 7:00 PM"), std::string("Later today's NHL games | Today 7:00 PM"));
  tv.home_abbr = "NYR";
  CHECK_EQ(recap_matchup(tv), std::string("BOS at NYR"));
  CHECK_EQ(recap_next_text(recap_matchup(tv), "Thu 6:00 PM"), std::string("Next: BOS at NYR Thu 6:00 PM"));
  // A neutral site (a bowl, a tournament): neither side is at home.
  tv.neutral = true;
  CHECK_EQ(recap_matchup(tv), std::string("BOS vs NYR"));
  CHECK_EQ(recap_next_text(recap_matchup(tv), "Thu 6:00 PM"), std::string("Next: BOS vs NYR Thu 6:00 PM"));
  tv.neutral = false;
  CHECK_EQ(recap_next_text("", "Thu 6:00 PM"), std::string("Next: Thu 6:00 PM"));
  // A tournament row's: the round, the matchup and the time, a line each.
  auto round_text = [](const char *round, const char *matchup, const char *when, size_t size = 80) {
    char out[80];
    recap_next_round_text(out, size, round, matchup, when);
    return std::string(out);
  };
  CHECK_EQ(round_text("National Championship", "LOU vs PITT", "Sun 2:30 PM"),
           std::string("National Championship\nLOU vs PITT\nSun 2:30 PM"));
  CHECK_EQ(round_text("Rose Bowl", "", "Fri 7:00 PM"), std::string("Rose Bowl\nFri 7:00 PM"));
  // One game of the round, and 12 letters are the widest word a 64x64 panel
  // has room for.
  CHECK_EQ(round_text("FCS Quarterfinals", "MONT at NDSU", "Fri 8:00 PM"),
           std::string("FCS Quarterfinal\nMONT at NDSU\nFri 8:00 PM"));
  CHECK_EQ(round_text("Regional Final", "UK vs WIS", "Sat 5:00 PM"),
           std::string("Regional Final\nUK vs WIS\nSat 5:00 PM"));
  CHECK_EQ(round_text("Rose Bowl", "TBD vs WAKE", "Fri 7:00 PM", 12), std::string("Rose Bowl\nT"));
  Final hockey = mkfinal(NHL, 99, 0, "BOS");
  CHECK(final_snapshot(hockey).sport == Sport::HOCKEY);
  CHECK(final_snapshot(mkfinal(NCAA, 99, 0, "OSU")).sport == Sport::FOOTBALL);

  // Three leagues at noon Thursday: seven games to come and yesterday's
  // finals.
  const int64_t h = 3600;
  RecapDays days;
  auto finals_day = [](uint8_t league, int32_t day, int n) {
    RecapDay d;
    d.league = league;
    d.day = day;
    for (int i = 0; i < n; i++)
      d.finals.push_back(mkfinal(league, 99, i, "F"));
    return d;
  };
  recap_merge(days, finals_day(NBA, thu - 1, 3));
  recap_merge(days, finals_day(NHL, thu - 1, 13));
  recap_merge(days, finals_day(MLB, thu - 1, 5));
  PendingList later = {
      mkpending(NBA, 99, noon + 7 * h + 1800, "N1"), mkpending(NBA, 99, noon + 8 * h + 1800, "N2"),
      mkpending(NHL, 99, noon + 7 * h, "H1"),        mkpending(NHL, 99, noon + 7 * h, "H2"),
      mkpending(NHL, 99, noon + 7 * h, "H3"),        mkpending(NHL, 99, noon + 8 * h, "H4"),
      mkpending(MLB, 99, noon + 4 * h, "B1"),
  };
  recap_absorb(days, {}, later, 0, noon);
  const LeagueMask three = league_bit(NBA) | league_bit(NHL) | league_bit(MLB);
  RecapCards cards = recap_cards(days, three, true, noon, zone_tm);
  // "Later today" and the seven in kickoff order, then the finals: the
  // other 15 of the 22 shared out one by one (NBA has only 3), no Next card
  CHECK_EQ(cards.size(), (size_t) (1 + 7 + 3 + 15));
  size_t later_n = 0, finals_n[kLeagueCount] = {}, headers = 0, first_header = cards.size();
  int64_t last_kick = 0;
  bool ordered = true;
  for (size_t i = 0; i < cards.size(); i++) {
    const RecapCard &k = cards[i];
    if (k.kind == RecapKind::LATER) {
      later_n++;
      int64_t kick = days[k.day].later[k.final].kickoff_epoch;
      if (kick < last_kick || i > first_header)
        ordered = false;
      last_kick = kick;
    } else if (k.kind == RecapKind::HEADER) {
      headers++;
      if (first_header == cards.size())
        first_header = i;
    } else if (k.kind == RecapKind::FINAL) {
      finals_n[days[k.day].league]++;
    }
    CHECK(k.kind != RecapKind::NEXT);
  }
  CHECK(cards[0].kind == RecapKind::LATER_HEADER);
  CHECK_EQ(later_n, (size_t) 7);
  CHECK(ordered);
  CHECK_EQ(first_header, (size_t) 8);
  CHECK_EQ(headers, (size_t) 3);
  CHECK_EQ(finals_n[NBA], (size_t) 3);
  CHECK_EQ(finals_n[NHL], (size_t) 7);
  CHECK_EQ(finals_n[MLB], (size_t) 5);
  CHECK_EQ(recap_card_ms(RecapKind::LATER_HEADER), (uint32_t) 4000);
  CHECK_EQ(recap_card_ms(RecapKind::LATER), (uint32_t) 7000);
  if (cards.size() > 1)
    CHECK_EQ(days[cards[1].day].later[cards[1].final].away_abbr, std::string("B1"));
  // A league the mode does not read has no cards
  cards = recap_cards(days, league_bit(NHL), false, noon, zone_tm);
  for (const auto &k : cards)
    if (k.kind == RecapKind::LATER || k.kind == RecapKind::FINAL || k.kind == RecapKind::HEADER)
      CHECK_EQ((int) days[k.day].league, (int) NHL);
  CHECK_EQ(cards.size(), (size_t) (1 + 4 + 1 + 13));

  // A game that has kicked off is gone the next time the cards are made
  cards = recap_cards(days, three, true, noon + 7 * h, zone_tm);
  later_n = 0;
  for (const auto &k : cards)
    if (k.kind == RecapKind::LATER)
      later_n++;
  CHECK_EQ(later_n, (size_t) 3);  // N1, N2 and H4 (B1 and H1-H3 have started)
  // With nothing left today the Next card comes back, after the finals
  cards = recap_cards(days, three, true, noon + 9 * h, zone_tm);
  CHECK(cards.front().kind == RecapKind::HEADER);
  CHECK(cards.back().kind == RecapKind::NEXT);
  CHECK_EQ(cards.size(), (size_t) (3 + 21 + 1));
  // A cap that leaves a league out gives it no header
  cards = recap_cards(days, three, false, noon + 9 * h, zone_tm, 2);
  CHECK_EQ(cards.size(), (size_t) 4);
  for (const auto &k : cards)
    CHECK((int) days[k.day].league != (int) MLB);

  // A later scan at 7:01 PM: B1 is final and H1 and H2 are under way. ESPN
  // still lists H3 as not started, but its time has passed, so it is not
  // kept; N1, N2 and H4 are. Today's MLB day now holds the final.
  FinalList today_finals = {mkfinal(MLB, 99, noon + 4 * h, "B1")};
  PendingList still = {later[0], later[1], later[4], later[5]};
  recap_absorb(days, today_finals, still, 0, noon + 7 * h + 60);
  CHECK_EQ(recap_count(days, MLB), (size_t) 6);
  size_t stored = 0;
  for (const auto &d : days)
    stored += d.later.size();
  CHECK_EQ(stored, (size_t) 3);
  // The NBA's two games are postponed at 7:05 PM: a scan ESPN answered for the
  // NBA leaves nothing on "Later today" for it. One it didn't answer for
  // keeps what the last read said, and H4 is on either way.
  PendingList hockey_left = {later[5]};
  RecapDays failed = days;
  recap_absorb(failed, today_finals, hockey_left, league_bit(NHL) | league_bit(MLB), noon + 7 * h + 300);
  recap_absorb(days, today_finals, hockey_left, league_bit(NHL) | league_bit(MLB) | league_bit(NBA),
               noon + 7 * h + 300);
  auto later_of = [](const RecapDays &from, uint8_t league) {
    size_t n = 0;
    for (const auto &d : from)
      if (d.league == league)
        n += d.later.size();
    return n;
  };
  CHECK_EQ(later_of(failed, NBA), (size_t) 2);
  CHECK_EQ(later_of(days, NBA), (size_t) 0);
  CHECK_EQ(later_of(days, NHL), (size_t) 1);
  CHECK_EQ(recap_count(days, NBA), (size_t) 3);  // yesterday's finals stay
  CHECK_EQ(recap_count(days, NBA, thu - 1), (size_t) 3);
  CHECK_EQ(recap_count(days, NBA, thu), (size_t) 0);
  // The next day the games to come are gone; the finals stay
  recap_trim(days, noon + 24 * h);
  stored = 0;
  for (const auto &d : days)
    stored += d.later.size();
  CHECK_EQ(stored, (size_t) 0);
  CHECK_EQ(recap_count(days, NHL), (size_t) 13);
  CHECK_EQ(recap_count(days, NBA), (size_t) 3);

  // Every league with two to come and a full NFL day of finals: eight
  // games to come, one from each of the first eight leagues, and the
  // finals come down to the 14 left of the 22
  RecapDays all;
  PendingList two_each;
  LeagueMask every = 0;
  for (const auto &info : kLeagues) {
    uint8_t l = (uint8_t) info.league;
    every |= league_bit(l);
    two_each.push_back(mkpending(l, 99, noon + 2 * h, "A"));
    two_each.push_back(mkpending(l, 99, noon + 3 * h, "B"));
  }
  recap_merge(all, finals_day(NFL, espn_day(noon, NFL) - 4, 20));
  recap_absorb(all, {}, two_each, 0, noon);
  stored = 0;
  for (const auto &d : all) {
    stored += d.later.size();
    CHECK(d.league != MCBB);  // the one the eight left out is not kept
  }
  CHECK_EQ(stored, kRecapLaterCap);
  cards = recap_cards(all, every, true, noon, zone_tm);
  later_n = 0;
  size_t nfl_finals = 0;
  for (const auto &k : cards) {
    if (k.kind == RecapKind::LATER)
      later_n++;
    else if (k.kind == RecapKind::FINAL)
      nfl_finals++;
  }
  CHECK_EQ(later_n, kRecapLaterCap);
  CHECK_EQ(nfl_finals, kRecapCap - kRecapLaterCap);
  CHECK_EQ(nfl_finals, (size_t) 14);
}

// The finals rotation's card for a match won on penalties says who won: the
// recorded Arsenal 1, Paris Saint-Germain 1 (Paris 4-3 on penalties), as one
// of its day's events.
static void test_shootout_final() {
  const std::string event = slurp("fixtures/event_soccer_pens.json");
  auto card = [](const std::string &doc) {
    LiveList live;
    FinalList finals;
    std::string day = "{\"events\":[" + doc + "]}";
    CHECK(parse_live_games(day, live, nullptr, &finals));
    CHECK_EQ(finals.size(), (size_t) 1);
    Final f = finals.empty() ? Final{} : finals[0];
    f.league = (uint8_t) League::MLS;
    return final_snapshot(f);
  };
  auto with = [&](const char *was, const char *now) {
    std::string doc = event;
    const size_t at = doc.find(was);
    CHECK(at != std::string::npos);
    return at == std::string::npos ? doc : doc.replace(at, strlen(was), now);
  };
  GameSnapshot g = card(event);
  CHECK_EQ(g.team_abbr, std::string("ARS"));
  CHECK_EQ(g.team_score, 1);
  CHECK_EQ(g.opp_score, 1);
  CHECK_EQ(recap_final_detail(g), std::string("PSG win 4-3 on penalties"));  // the ticker
  // One big game's row has 10 letters: ESPN's words, not the ticker's cut off
  char row[11];
  big_board_word(row, sizeof(row), g, tm{}, tm{});
  CHECK_EQ(std::string(row), std::string("FT-Pens"));
  CHECK_EQ(clock_text(g), std::string("PENS"));
  CHECK(shootout_decides(g) && g.soc.opp_shootout == 4);
  // The away side's win, 5-4
  g = card(with("\"shootoutScore\":3", "\"shootoutScore\":5"));
  CHECK_EQ(recap_final_detail(g), std::string("ARS win 5-4 on penalties"));
  // No shootout score sent: ESPN's own words, as before
  g = card(with("\"shootoutScore\":3", "\"x\":3"));
  CHECK_EQ(recap_final_detail(g), std::string("FT-Pens"));
  // Every other final keeps its words
  std::string day = slurp("fixtures/day_mls_20261028.json");
  LiveList live;
  FinalList finals;
  CHECK(parse_live_games(day, live, nullptr, &finals));
  for (Final &f : finals) {
    f.league = (uint8_t) League::MLS;
    CHECK_EQ(recap_final_detail(final_snapshot(f)), std::string("FT"));
    CHECK_EQ(clock_text(final_snapshot(f)), std::string("FT"));
  }
}

// A day read for each league that had no recorded day: WNBA, MLS, the
// Premier League, the NWSL, men's college hockey, college baseball and
// college softball. Each is a past date, so every game is a final: the live
// games scan finds nothing on now and nothing to come, the finals come in
// ESPN's order, and the team-day read finds no game on now for a team that
// played or one that was off. The expected values were read by hand from the
// documents.
static void test_league_days() {
  struct Day {
    League league;
    const char *file;
    const char *noon;  // noon Eastern that day
    const char *url;   // what the panel reads for it, and what was recorded
    size_t finals;
    uint32_t played, off;  // a team on the scoreboard, a team not on it
  } days[] = {
      {League::WNBA, "fixtures/day_wnba_20260830.json", "2026-08-30T16:00Z",
       "https://site.api.espn.com/apis/site/v2/sports/basketball/wnba/scoreboard?dates=20260830", 4, 8, 9},  // MIN; NY
      {League::MLS, "fixtures/day_mls_20261028.json", "2026-10-28T16:00Z",
       "https://site.api.espn.com/apis/site/v2/sports/soccer/usa.1/scoreboard?dates=20261028", 14, 18267,
       18966},  // CIN; LAFC
      {League::EPL, "fixtures/day_epl_20261031.json", "2026-10-31T16:00Z",
       "https://site.api.espn.com/apis/site/v2/sports/soccer/eng.1/scoreboard?dates=20261031", 8, 382, 359},  // MNC; ARS
#if LEAGUE_NWSL()
      {League::NWSL, "fixtures/day_nwsl_20261108.json", "2026-11-08T17:00Z",
       "https://site.api.espn.com/apis/site/v2/sports/soccer/usa.nwsl/scoreboard?dates=20261108", 2, 15363,
       20907},  // SEA; KC
#endif
#if LEAGUE_GLEAGUE()
      {League::GLEAGUE, "fixtures/day_gleague_20261213.json", "2026-12-13T17:00Z",
       "https://site.api.espn.com/apis/site/v2/sports/basketball/nba-development/scoreboard?dates=20261213", 7, 129713,
       128019},  // VAL; RCR
#endif
      {League::MCHK, "fixtures/day_mchk_20261205.json", "2026-12-05T17:00Z",
       "https://site.api.espn.com/apis/site/v2/sports/hockey/mens-college-hockey/scoreboard?dates=20261205", 27, 225,
       213},  // BRWN; PSU
#if LEAGUE_CBASE()
      {League::CBASE, "fixtures/day_cbase_20260531.json", "2026-05-31T16:00Z",
       "https://site.api.espn.com/apis/site/v2/sports/baseball/college-baseball/scoreboard?dates=20260531", 3, 66,
       117},  // UCLA; CLEM
#endif
#if LEAGUE_CSOFT()
      {League::CSOFT, "fixtures/day_csoft_20260528.json", "2026-05-28T16:00Z",
       "https://site.api.espn.com/apis/site/v2/sports/baseball/college-softball/scoreboard?dates=20260528", 4, 560,
       506},  // ALA; ECU
#endif
  };
  for (const auto &d : days) {
    CHECK_EQ(scan_url(d.league, parse_iso8601_z(d.noon)), std::string(d.url));
    std::string doc = slurp(d.file);
    LiveList live;
    FinalList finals;
    PendingList later;
    int64_t next = -1;
    CHECK(parse_live_games(doc, live, &next, &finals, &later));
    CHECK_EQ(live.size(), (size_t) 0);
    CHECK_EQ(later.size(), (size_t) 0);
    CHECK_EQ(next, (int64_t) 0);
    CHECK_EQ(finals.size(), d.finals);
    for (const auto &f : finals) {
      CHECK(f.away_id != 0 && f.home_id != 0);
      CHECK(!f.away_abbr.empty() && !f.home_abbr.empty());
    }
    Schedule none;
    CHECK_EQ(parse_team_game(doc, d.played, std::string(), none), 0);
    CHECK_EQ(parse_team_game(doc, d.off, std::string(), none), 0);
    CHECK(!parse_team_game_str(doc, d.played, none));
    CHECK(none.event_id.empty());
  }

  // A day's finals alone, into out (cleared first)
  auto finals_of = [](const char *file, FinalList &out) {
    std::string doc = slurp(file);
    LiveList live;
    out.clear();
    return parse_live_games(doc, live, nullptr, &out);
  };

  // WNBA, 8/30: four finals, the away side first like a broadcast
  FinalList f;
  CHECK(finals_of("fixtures/day_wnba_20260830.json", f));
  if (f.size() == 4) {
    CHECK_EQ(f[0].away_abbr, std::string("MIN"));
    CHECK_EQ(f[0].home_abbr, std::string("ATL"));
    CHECK_EQ(f[0].away_id, (uint32_t) 8);
    CHECK_EQ(f[0].home_id, (uint32_t) 20);
    CHECK_EQ(f[0].away_score, 81);
    CHECK_EQ(f[0].home_score, 89);
    CHECK_EQ(f[0].detail, std::string("Final"));
    CHECK_EQ(f[0].away_record, std::string("31-9"));
    CHECK_EQ(f[0].home_record, std::string("26-14"));
    CHECK_EQ(f[0].away_color, std::string("266092"));
    CHECK_EQ(f[0].home_color, std::string("e31837"));
    CHECK_EQ(f[0].kickoff_epoch, parse_iso8601_z("2026-08-30T19:00Z"));
    CHECK_EQ((int) f[0].rank, 99);
    CHECK_EQ(f[2].away_abbr, std::string("GS"));
    CHECK_EQ(f[2].away_id, (uint32_t) 129689);
    CHECK_EQ(f[2].home_id, (uint32_t) 132052);  // POR
    CHECK_EQ(f[3].away_abbr, std::string("CON"));
    CHECK_EQ(f[3].home_score, 97);
    CHECK_EQ(f[3].kickoff_epoch, parse_iso8601_z("2026-08-31T00:30Z"));
    Final fin = f[3];
    fin.league = (uint8_t) League::WNBA;
    GameSnapshot g = final_snapshot(fin);
    CHECK(g.sport == Sport::BASKETBALL);
    CHECK_EQ(g.team_abbr, std::string("CON"));
    CHECK_EQ(g.team_score, 71);
    CHECK_EQ(g.opp_score, 97);
  }

  // A league's finals that ended level
  auto draws = [](const FinalList &l) {
    size_t n = 0;
    for (const auto &x : l)
      n += x.away_score == x.home_score ? 1 : 0;
    return n;
  };

  // MLS, 10/28: fourteen finals at full time, four of them draws (0-0 among
  // them), in ESPN's order: by kickoff, games at the same time not by
  // event id
  CHECK(finals_of("fixtures/day_mls_20261028.json", f));
  CHECK_EQ(draws(f), (size_t) 4);
  if (f.size() == 14) {
    CHECK_EQ(f[0].away_abbr, std::string("MTL"));
    CHECK_EQ(f[0].home_abbr, std::string("CLT"));
    CHECK_EQ(f[0].home_score, 4);
    CHECK_EQ(f[0].detail, std::string("FT"));
    CHECK_EQ(f[1].away_abbr, std::string("CIN"));
    CHECK_EQ(f[1].home_abbr, std::string("MIA"));
    CHECK_EQ(f[1].away_score, 2);
    CHECK_EQ(f[1].home_score, 2);
    CHECK_EQ(f[1].away_record, std::string("11-10-11"));
    CHECK_EQ(f[1].home_record, std::string("15-11-6"));
    CHECK_EQ(f[9].away_abbr, std::string("PHI"));
    CHECK_EQ(f[9].home_abbr, std::string("NSH"));
    CHECK_EQ(f[9].away_score, 0);
    CHECK_EQ(f[9].home_score, 0);
    CHECK_EQ(f[11].away_abbr, std::string("COL"));  // 761917, listed before 761916 at the same 2:30Z
    CHECK_EQ(f[12].away_abbr, std::string("HOU"));
    CHECK_EQ(f[13].away_abbr, std::string("SD"));
    CHECK_EQ(f[13].home_abbr, std::string("VAN"));
    CHECK_EQ(f[13].kickoff_epoch, parse_iso8601_z("2026-10-29T02:30Z"));
  }

  // The Premier League, 10/31: eight finals, two draws, a home side beaten
  // (BHA won at MNC) and a color in capitals
  CHECK(finals_of("fixtures/day_epl_20261031.json", f));
  CHECK_EQ(draws(f), (size_t) 2);
  if (f.size() == 8) {
    CHECK_EQ(f[0].away_abbr, std::string("MAN"));
    CHECK_EQ(f[0].home_abbr, std::string("CHE"));
    CHECK_EQ(f[0].away_score, 0);
    CHECK_EQ(f[0].home_score, 2);
    CHECK_EQ(f[0].detail, std::string("FT"));
    CHECK_EQ(f[0].kickoff_epoch, parse_iso8601_z("2026-10-31T12:30Z"));
    CHECK_EQ(f[3].away_abbr, std::string("SUN"));
    CHECK_EQ(f[3].away_color, std::string("EB172B"));
    CHECK_EQ(parse_color(f[3].away_color), (uint32_t) 0xEB172B);
    CHECK_EQ(f[4].away_abbr, std::string("IPS"));
    CHECK_EQ(f[4].away_score, 2);
    CHECK_EQ(f[4].home_score, 2);
    CHECK_EQ(f[5].away_abbr, std::string("BHA"));
    CHECK_EQ(f[5].away_score, 1);
    CHECK_EQ(f[5].home_score, 0);
    CHECK_EQ(f[5].home_record, std::string("7-0-2"));
    CHECK_EQ(f[7].away_abbr, std::string("FUL"));
    CHECK_EQ(f[7].home_abbr, std::string("AVL"));
    CHECK_EQ(f[7].kickoff_epoch, parse_iso8601_z("2026-10-31T20:00Z"));
    Final fin = f[7];
    fin.league = (uint8_t) League::EPL;
    GameSnapshot g = final_snapshot(fin);
    CHECK(g.sport == Sport::SOCCER);
    CHECK_EQ(g.team_logo, team_logo_url(League::EPL, 370, "FUL"));
  }

#if LEAGUE_NWSL()
  // The NWSL, 11/8: the two playoff semifinals. ESPN sends no records for
  // them, and both of the second game's sides are black.
  CHECK(finals_of("fixtures/day_nwsl_20261108.json", f));
  if (f.size() == 2) {
    CHECK_EQ(f[0].away_abbr, std::string("SEA"));
    CHECK_EQ(f[0].home_abbr, std::string("GFC"));
    CHECK_EQ(f[0].away_id, (uint32_t) 15363);
    CHECK_EQ(f[0].home_id, (uint32_t) 15364);
    CHECK_EQ(f[0].away_score, 0);
    CHECK_EQ(f[0].home_score, 1);
    CHECK_EQ(f[0].detail, std::string("FT"));
    CHECK_EQ(f[0].away_record, std::string(""));
    CHECK_EQ(f[0].home_record, std::string(""));
    CHECK_EQ(f[0].kickoff_epoch, parse_iso8601_z("2026-11-08T17:30Z"));
    CHECK_EQ(f[1].away_abbr, std::string("POR"));
    CHECK_EQ(f[1].home_abbr, std::string("WAS"));
    CHECK_EQ(f[1].away_score, 1);
    CHECK_EQ(f[1].home_score, 4);
    CHECK_EQ(f[1].away_color, std::string("000000"));
    CHECK_EQ(f[1].home_color, std::string("000000"));
    Final fin = f[1];
    fin.league = (uint8_t) League::NWSL;
    CHECK(final_snapshot(fin).sport == Sport::SOCCER);
  }
#endif

  // Men's college hockey, 12/5: 27 finals, six in overtime, 14 with a ranked
  // side. ESPN sends no team colors, except "NULL" for Augustana, which
  // draws as the default white.
  CHECK(finals_of("fixtures/day_mchk_20261205.json", f));
  size_t ot = 0, ranked = 0;
  for (const auto &x : f) {
    ot += x.detail == "Final/OT" ? 1 : 0;
    ranked += x.rank < 99 ? 1 : 0;
  }
  CHECK_EQ(ot, (size_t) 6);
  CHECK_EQ(ranked, (size_t) 14);
  if (f.size() == 27) {
    CHECK_EQ(f[0].away_abbr, std::string("BENT"));
    CHECK_EQ(f[0].home_abbr, std::string("ARMY"));
    CHECK_EQ(f[0].away_score, 2);
    CHECK_EQ(f[0].home_score, 3);
    CHECK_EQ(f[0].detail, std::string("Final/OT"));
    CHECK_EQ((int) f[0].rank, 15);
    CHECK_EQ((int) f[0].away_rank, 99);
    CHECK_EQ((int) f[0].home_rank, 15);
    CHECK_EQ(f[0].home_record, std::string("11-3-0"));
    CHECK_EQ(f[0].away_color, std::string(""));
    CHECK_EQ(f[0].home_color, std::string(""));
    // #1 WISC won at #2 MICH in overtime
    CHECK_EQ(f[20].away_abbr, std::string("WISC"));
    CHECK_EQ(f[20].home_abbr, std::string("MICH"));
    CHECK_EQ(f[20].away_score, 5);
    CHECK_EQ(f[20].home_score, 4);
    CHECK_EQ(f[20].detail, std::string("Final/OT"));
    CHECK_EQ((int) f[20].rank, 1);
    CHECK_EQ((int) f[20].away_rank, 1);
    CHECK_EQ((int) f[20].home_rank, 2);
    CHECK_EQ(f[22].home_abbr, std::string("AUSD"));
    CHECK_EQ(f[22].home_color, std::string("NULL"));
    CHECK_EQ((int) f[22].rank, 6);
    Final fin = f[22];
    fin.league = (uint8_t) League::MCHK;
    GameSnapshot g = final_snapshot(fin);
    CHECK(g.sport == Sport::HOCKEY);
    CHECK_EQ(parse_color(g.opp_color), (uint32_t) 0xFFFFFF);
    CHECK_EQ(parse_color(g.team_color), (uint32_t) 0xFFFFFF);
    CHECK_EQ(f[26].away_abbr, std::string("AKFB"));
    CHECK_EQ(f[26].home_abbr, std::string("UAA"));
    CHECK_EQ(f[26].away_score, 5);
    CHECK_EQ(f[26].home_score, 0);
    CHECK_EQ(f[26].kickoff_epoch, parse_iso8601_z("2026-12-06T03:00Z"));
  }
}

static void test_backoff() {
  // Jitter lands in the upper half of the doubled delay.
  CHECK_EQ(backoff_ms(1, false, 0, 0), 15000u);
  CHECK_EQ(backoff_ms(1, false, 0, 15000), 30000u);
  CHECK_EQ(backoff_ms(1, false, 0, 15001), 15000u);  // wraps, never past the delay
  CHECK_EQ(backoff_ms(2, false, 0, 30000), 60000u);
  CHECK_EQ(backoff_ms(3, false, 0, 60000), 120000u);
  // Ordinary failures stop doubling at 10 minutes, even after a long run.
  CHECK_EQ(backoff_ms(6, false, 0, 300000), 600000u);
  CHECK_EQ(backoff_ms(200, false, 0, 300000), 600000u);
  CHECK_EQ(backoff_ms(200, false, 0, 0), 300000u);
  // 403/429 start at 5 minutes and stop at an hour.
  CHECK_EQ(backoff_ms(1, true, 0, 150000), 300000u);
  CHECK_EQ(backoff_ms(1, true, 0, 0), 150000u);
  CHECK_EQ(backoff_ms(2, true, 0, 300000), 600000u);
  CHECK_EQ(backoff_ms(250, true, 0, 1800000), 3600000u);
  // Every jitter value stays inside its window.
  for (uint32_t r = 0; r < 100000; r += 977) {
    uint32_t w = backoff_ms(4, false, 0, r * 7919u);
    CHECK(w >= 120000u && w <= 240000u);
  }
  // Retry-After is honored when it is longer, capped at the hour, with up to
  // a quarter on top. A shorter one does not cut the backoff.
  CHECK_EQ(backoff_ms(1, true, 900000, 0), 900000u);
  CHECK_EQ(backoff_ms(1, true, 900000, 225000), 1125000u);
  CHECK_EQ(backoff_ms(1, true, 9000000, 0), 3600000u);
  CHECK_EQ(backoff_ms(1, true, 10000, 0), 150000u);
  CHECK_EQ(backoff_ms(1, false, 900000, 0), 15000u);  // only a refusal carries it
  CHECK_EQ(parse_retry_after_ms("120"), 120000u);
  CHECK_EQ(parse_retry_after_ms("0"), 0u);
  CHECK_EQ(parse_retry_after_ms(""), 0u);
  CHECK_EQ(parse_retry_after_ms("Wed, 21 Oct 2015 07:28:00 GMT"), 0u);
  CHECK_EQ(parse_retry_after_ms("1234567"), 0u);
  CHECK_EQ(parse_retry_after_ms("90"), 90000u);
  CHECK_EQ(parse_retry_after_ms("999999"), 999999000u);
  CHECK_EQ(parse_retry_after_ms("12x"), 0u);
  CHECK_EQ(parse_retry_after_ms("-5"), 0u);
  CHECK(is_throttle_status(403));
  CHECK(is_throttle_status(429));
  CHECK(!is_throttle_status(404));
  CHECK(!is_throttle_status(503));
}

// A response body handed out `chunk` bytes at a time, like the HTTP socket.
struct ChunkSource {
  const std::string &s;
  size_t chunk;
  size_t pos = 0;
  int read(uint8_t *buf, size_t max) {
    size_t n = std::min(std::min(max, chunk), s.size() - pos);
    memcpy(buf, s.data() + pos, n);
    pos += n;
    return (int) n;
  }
};

static gz::Work gz_work;  // 44 KB, too big for the stack

// Inflates everything, but gives up past 4 MB: a bug that inflates forever
// fails here instead of eating the machine's memory.
static std::string inflate_all(const std::string &packed, size_t chunk, size_t out_chunk, bool &failed) {
  ChunkSource src{packed, chunk};
  gz::Inflate<ChunkSource> inf(src, &gz_work);
  std::string out;
  std::vector<uint8_t> buf(out_chunk);
  int n;
  while ((n = inf.read(buf.data(), buf.size())) > 0 && out.size() < (4u << 20))
    out.append((const char *) buf.data(), (size_t) n);
  failed = n < 0 || inf.failed() || out.size() >= (4u << 20);
  return out;
}

// The reader under every JSON parse on the panel (byte_source.h): single
// bytes and copies come out in order across block edges, and the end is final.
static void test_byte_source() {
  struct Blocks : ByteSource {
    std::vector<std::string> blocks;
    int calls{0};
    explicit Blocks(std::vector<std::string> b) : blocks(std::move(b)) {}
    size_t next_block(char *buf, size_t n) override {
      if ((size_t) this->calls >= this->blocks.size()) {
        this->calls++;
        return 0;
      }
      return this->blocks[this->calls++].copy(buf, n);
    }
  };
  // A socket that gives 3, 1 and 4 bytes, then has more after its end
  Blocks in({"ab\xff", "d", "efgh", "", "late"});
  char out[8] = {};
  CHECK_EQ(in.read(), (int) 'a');
  CHECK_EQ((int) in.readBytes(out, 4), 4);
  CHECK_EQ(std::string(out, 4), std::string("b\xff" "de"));
  CHECK_EQ(in.read(), (int) 'f');
  CHECK_EQ((int) in.readBytes(out, 8), 2);  // cut short: what there was
  CHECK_EQ(std::string(out, 2), std::string("gh"));
  CHECK_EQ(in.read(), -1);
  CHECK_EQ((int) in.readBytes(out, 8), 0);
  CHECK_EQ(in.calls, 4);  // not asked again after the end
  // A byte over 127 isn't taken for the end
  Blocks high({"\xff"});
  CHECK_EQ(high.read(), 255);
  CHECK_EQ(high.read(), -1);
  // Nothing at all
  Blocks none({});
  CHECK_EQ(none.read(), -1);
  CHECK_EQ((int) none.readBytes(out, 1), 0);
  CHECK_EQ(none.calls, 1);
  // Whole blocks of 1 KB, a copy longer than one
  Blocks big({std::string(1024, 'x'), std::string(1024, 'y'), "z"});
  std::string all(3000, '\0');
  CHECK_EQ((int) big.readBytes(&all[0], all.size()), 2049);
  CHECK_EQ(all.substr(0, 2049), std::string(1024, 'x') + std::string(1024, 'y') + "z");
}

static void test_gzip() {
  CHECK(gz::is_gzip_encoding("gzip"));
  CHECK(gz::is_gzip_encoding(" gzip"));
  CHECK(!gz::is_gzip_encoding(""));
  CHECK(!gz::is_gzip_encoding(nullptr));
  CHECK(!gz::is_gzip_encoding("br"));
  CHECK(!gz::is_gzip_encoding("gzipx"));

  // 167 KB of JSON, so the 32 KB window wraps five times. Written by
  // Python's gzip with the file name in the header (FNAME).
  std::string raw = slurp("fixtures/scoreboard_ncaa_live.json");
  std::string packed = slurp("fixtures/scoreboard_ncaa_live.json.gz");
  CHECK(packed.size() > 10 && packed.size() < raw.size() / 8);
  for (size_t in_chunk : {(size_t) 1, (size_t) 7, (size_t) 1024, (size_t) 1 << 20}) {
    for (size_t out_chunk : {(size_t) 1, (size_t) 333, (size_t) 1024}) {
      if (in_chunk == 1 && out_chunk == 1)
        continue;  // slow and adds nothing over the others
      bool failed = true;
      std::string out = inflate_all(packed, in_chunk, out_chunk, failed);
      CHECK(!failed);
      CHECK(out == raw);
    }
  }

  // ArduinoJson reads the game straight out of the inflater, the way the
  // firmware does, and the counts are the wire and the JSON sizes.
  {
    ChunkSource src{packed, 1024};
    gz::Body<ChunkSource> body(src, &gz_work);
    GameSnapshot g;
    CHECK(body.gzip());
    CHECK(parse_scoreboard(body, kLiveEvent, kBoise, g));
    CHECK(g.state == GameState::IN);
    CHECK_EQ(g.opp_abbr, std::string("ORE"));
    CHECK_EQ(g.down_distance, std::string("3rd & 10 at BOIS 25"));
    CHECK(body.wire_bytes() > 0 && body.wire_bytes() <= packed.size());
    CHECK(body.json_bytes() > body.wire_bytes() * 5 && body.json_bytes() <= raw.size());
  }

  // A plain reply (no Content-Encoding) goes through the same reader as it is.
  {
    ChunkSource src{raw, 1024};
    gz::Body<ChunkSource> body(src, nullptr);
    GameSnapshot g;
    CHECK(!body.gzip());
    CHECK(parse_scoreboard(body, kLiveEvent, kBoise, g));
    CHECK_EQ(g.down_distance, std::string("3rd & 10 at BOIS 25"));
    CHECK_EQ(body.wire_bytes(), body.json_bytes());
  }

  // A reply recorded from ESPN itself with Accept-Encoding: gzip (2026-10-13).
  {
    std::string espn = slurp("fixtures/espn_team_nfl_dal.json.gz");
    ChunkSource src{espn, 1460};
    gz::Body<ChunkSource> body(src, &gz_work);
    Schedule d;
    CHECK(parse_team(body, d));
    CHECK(d.valid);
    CHECK_EQ(d.team_color, std::string("002a5c"));
    CHECK_EQ(body.wire_bytes(), espn.size());
  }

  // Every optional header field (FEXTRA, FNAME, FCOMMENT, FHCRC) is skipped.
  {
    size_t name_end = packed.find('\0', 10);
    CHECK((packed[3] & 0x08) != 0 && name_end != std::string::npos);
    std::string h = packed.substr(0, 10);
    h[3] = 0x04 | 0x08 | 0x10 | 0x02;
    h += std::string("\x05\x00", 2) + "extra";
    h += std::string("x.json", 7);
    h += std::string("a comment", 10);
    h += std::string("\x00\x00", 2);
    bool failed = true;
    CHECK(inflate_all(h + packed.substr(name_end + 1), 7, 1024, failed) == raw);
    CHECK(!failed);
  }

  // Cut short anywhere (even one byte before the trailer), not gzip at all,
  // or corrupt: an error, never a hang and never output past the real body.
  {
    for (size_t cut : {packed.size() / 2, packed.size() - 9, (size_t) 30, (size_t) 11}) {
      bool failed = false;
      std::string out = inflate_all(packed.substr(0, cut), 1024, 1024, failed);
      CHECK(failed);
      CHECK(out.size() <= raw.size());
      CHECK(raw.compare(0, out.size(), out) == 0);
    }
    bool failed = false;
    inflate_all(raw.substr(0, 5000), 1024, 1024, failed);
    CHECK(failed);
    failed = false;
    inflate_all(packed.substr(0, 9), 1024, 1024, failed);
    CHECK(failed);
    std::string bad = packed;
    for (size_t i = 200; i < 400; i++)
      bad[i] = (char) 0xff;
    failed = false;
    std::string out = inflate_all(bad, 1024, 1024, failed);
    CHECK(failed || out != raw);
    CHECK(out.size() < (4u << 20));
    failed = false;
    CHECK(inflate_all(std::string(), 1024, 1024, failed).empty());
    CHECK(failed);
  }

  // A cut-short body ends the JSON parse with an error, not a hang.
  {
    std::string half = packed.substr(0, packed.size() / 2);
    ChunkSource src{half, 1024};
    gz::Body<ChunkSource> body(src, &gz_work);
    std::vector<LiveGame> live;
    CHECK(!parse_live_games(body, live, nullptr, nullptr));
  }
}

// Favorites' side polls (another favorite's game has the board) keep out of
// the board's miss count, freshness and back-off.
static void test_fav_side_polls() {
  const uint32_t base = 30 * 1000, min = 60 * 1000;
  CHECK_EQ(side_poll_wait_ms(0, base), base);
  CHECK_EQ(side_poll_wait_ms(1, base), 5 * min);
  CHECK_EQ(side_poll_wait_ms(2, base), 10 * min);
  CHECK_EQ(side_poll_wait_ms(4, base), 40 * min);
  CHECK_EQ(side_poll_wait_ms(5, base), 60 * min);
  CHECK_EQ(side_poll_wait_ms(255, base), 60 * min);

  // A side poll that worked clears nothing: the board's own poll may be the
  // one failing, and its "Waiting on ESPN" must still come.
  FavPollEffect fx = fav_poll_effect(true, true, false, false);
  CHECK(!fx.mark_good && !fx.clear_backoff && !fx.count_miss && !fx.back_off);
  // One that failed counts no miss and starts no back-off, so the board's
  // 10 s poll keeps its pace.
  fx = fav_poll_effect(false, true, false, false);
  CHECK(!fx.count_miss && !fx.back_off);
  // A refusal is everyone's: back off.
  fx = fav_poll_effect(false, true, true, false);
  CHECK(!fx.count_miss && fx.back_off);
  // The board's own game, or a read with nothing on the board: as before.
  fx = fav_poll_effect(true, false, false, true);
  CHECK(fx.mark_good && fx.clear_backoff);
  fx = fav_poll_effect(false, false, false, true);
  CHECK(fx.count_miss && fx.back_off && !fx.mark_good);
  // Another favorite's refresh read worked: ESPN answered, but the board's
  // game wasn't read, so its freshness stays.
  fx = fav_poll_effect(true, false, false, false);
  CHECK(!fx.mark_good && fx.clear_backoff && !fx.count_miss && !fx.back_off);
  // One that failed (its team read or its game read) leaves the board's miss
  // count and pace alone, as a side poll does; it retries on its own clock.
  fx = fav_poll_effect(false, false, false, false);
  CHECK(!fx.count_miss && !fx.back_off && !fx.mark_good && !fx.clear_backoff);
  // Except a refusal.
  fx = fav_poll_effect(false, false, true, false);
  CHECK(!fx.count_miss && fx.back_off);
  // The board's own read refused: a miss and a back-off.
  fx = fav_poll_effect(false, false, true, true);
  CHECK(fx.count_miss && fx.back_off);
}

// After a My team game poll failed: read the team again now, or back off.
static void test_reread_after_poll() {
  // A transport failure (timeout, 5xx): back off, as before.
  CHECK(!reread_team_after_poll(false, false, false, false));
  // ESPN served no such game (a 404, another game's document): read the team
  // once; if it names the same game again, back off.
  CHECK(reread_team_after_poll(false, true, false, false));
  CHECK(!reread_team_after_poll(false, true, false, true));
  // The boot cache's game didn't poll: read the team, whatever the failure.
  CHECK(reread_team_after_poll(true, false, false, false));
  CHECK(reread_team_after_poll(true, true, false, true));
  // A refusal waits out the back-off in every case.
  CHECK(!reread_team_after_poll(true, true, true, false));
  CHECK(!reread_team_after_poll(false, true, true, false));
}

// The same for a favorite's game in Favorite teams.
static void test_reread_fav_after_poll() {
  const GameState pre = GameState::PRE, in = GameState::IN, post = GameState::POST;
  // Before the start, a game ESPN doesn't serve: the team, at once, and once.
  CHECK(reread_fav_after_poll(true, false, false, pre, 1));
  CHECK(!reread_fav_after_poll(true, false, true, pre, 2));
  // A timeout, a 5xx or a refusal backs off.
  CHECK(!reread_fav_after_poll(false, false, false, pre, 5));
  CHECK(!reread_fav_after_poll(true, true, false, pre, 1));
  // Under way, a single 404 can be a hiccup: the second in a row counts.
  CHECK(!reread_fav_after_poll(true, false, false, in, 1));
  CHECK(reread_fav_after_poll(true, false, false, in, 2));
  CHECK(!reread_fav_after_poll(true, false, true, in, 3));
  // A final keeps the board for its time; with no card there is no game to lose.
  CHECK(!reread_fav_after_poll(true, false, false, post, 9));
  CHECK(!reread_fav_after_poll(true, false, false, GameState::NOT_FOUND, 9));
}

// The board's game never answers and the rest of ESPN does, or doesn't
// either: which of its poll and the other favorites' team reads goes, one a
// wait, in the order start_fav_job_ takes them.
static void test_team_read_first() {
  CHECK(!team_read_first(0, true));  // ESPN answers: the live score goes first
  CHECK(!team_read_first(0, false));
  CHECK(team_read_first(1, true));
  CHECK(!team_read_first(1, false));
  // The count stops at 255 after two days of outage. They still take turns.
  CHECK(team_read_first(255, true));
  CHECK(!team_read_first(255, false));

  CHECK(team_read_ends_run(false, true, false, false));   // the team and its game
  CHECK(team_read_ends_run(false, false, true, false));   // the team has no game
  CHECK(team_read_ends_run(true, false, false, false));   // the board's own: a short wait, then again
  CHECK(!team_read_ends_run(true, false, false, true));   // its game refused: the wait keeps growing
  CHECK(!team_read_ends_run(false, false, false, false));
  CHECK(!team_read_ends_run(false, false, false, true));
}

// Two favorites as start_fav_job_ and apply_fav_job_ take them, both always
// due: P the board's poll, T the team read of one with no card yet. board and
// game are the HTTP status of the two games, team of the team page.
static std::string fav_turns(int board, int team, int game, int n, uint32_t *longest) {
  Backoff b;
  bool polled_last = false;
  std::string order;
  *longest = 0;
  for (int i = 0; i < n; i++) {
    const bool poll = !team_read_first(b.streak, polled_last) && (b.streak != 0 || !polled_last);
    polled_last = poll;
    order += poll ? 'P' : 'T';
    const int status = poll ? board : team != 200 ? team : game;
    const bool refused = is_throttle_status(status);
    bool ours = poll;
    if (!poll && team != 200)
      ours = b.streak != 0;
    if (!poll && team == 200 && team_read_ends_run(false, game == 200, false, refused))
      b.clear();
    const FavPollEffect fx = fav_poll_effect(status == 200, false, refused, ours);
    if (fx.clear_backoff)
      b.clear();
    if (fx.back_off)
      *longest = std::max(*longest, b.fail(refused, 0, 0));
  }
  return order;
}

static void test_fav_turns() {
  uint32_t longest = 0;
  // Nothing answers: turns, each after its own wait.
  CHECK_EQ(fav_turns(500, 500, 500, 6, &longest), std::string("PTPTPT"));
  // The board's game is gone, the rest works: the other favorite gets read.
  CHECK_EQ(fav_turns(404, 200, 200, 4, &longest), std::string("PTPT"));
  // The other favorite's game is refused and its team page isn't: the live
  // score keeps its turn, and a good score ends the wait.
  CHECK_EQ(fav_turns(200, 200, 403, 6, &longest), std::string("PTPTPT"));
  CHECK_EQ(longest, kThrottleBaseMs / 2);
  // Both games refused: the wait still grows to its hour.
  fav_turns(403, 200, 403, 12, &longest);
  CHECK_EQ(longest, kThrottleCapMs / 2);
  // Both gone: a team page that answers doesn't start the wait over.
  fav_turns(404, 200, 404, 24, &longest);
  CHECK_EQ(longest, kBackoffCapMs / 2);
}

// Live games: a game ESPN stopped serving is left for another one.
static void test_scan_for_gone_game() {
  CHECK(scan_for_gone_game(true, true, 2));
  CHECK(!scan_for_gone_game(true, true, 1));    // one 404: asked again first
  CHECK(!scan_for_gone_game(true, false, 9));   // Refresh scores in an outage: the same game
  CHECK(!scan_for_gone_game(false, true, 9));   // looked already, and it is still the one listed
}

// The first failed poll of a game asks for it once more at once; a look
// through every league always waits.
static void test_gone_game_waits() {
  CHECK(!gone_game_waits(true, 1));
  CHECK(gone_game_waits(true, 2));
  CHECK(gone_game_waits(true, 255));
  CHECK(!gone_game_waits(false, 9));  // Favorite teams and My team read one team, once per game
  // Whatever the count, a look never comes without a wait before it.
  for (int m = 0; m < 256; m++)
    CHECK(!scan_for_gone_game(true, true, (uint8_t) m) || gone_game_waits(true, (uint8_t) m));
}

// Live games with every listed game a 404 and every look answered, in the
// order start_job_ and apply_job_ take the steps. Returns the looks started
// in `minutes`, and the shortest time between two of them.
static int gone_looks(int listed, bool best, int minutes, uint8_t misses, uint32_t *shortest) {
  LiveList live;
  for (int i = 0; i < listed; i++) {
    LiveGame g;
    g.event_id = std::to_string(401910011 + i);
    g.away_id = 10 + i;
    g.home_id = 100 + i;
    live.push_back(g);
  }
  std::string board = live[0].event_id, gone;
  GameSnapshot card;
  card.valid = true;
  card.state = GameState::IN;
  Backoff b;
  bool asked = false;
  uint32_t t = 0, last = 0, rnd = 1;
  int looks = 0;
  *shortest = UINT32_MAX;
  while (t < (uint32_t) minutes * 60 * 1000) {
    rnd = rnd * 1103515245u + 12345u;
    if (scan_for_gone_game(asked, gone == board, misses)) {
      asked = false;
      if (looks++ > 0 && t - last < *shortest)
        *shortest = t - last;
      last = t;
      t += 1000;  // the leagues answer; the run of failures stays
      std::vector<size_t> pick;
      for (size_t i = 0; i < live.size(); i++)
        if (live[i].event_id != board)
          pick.push_back(i);
      if (pick.empty())
        pick.push_back(0);
      const LiveGame &g = live[best ? best_live_game(live, board, false) : pick[(rnd >> 16) % pick.size()]];
      if (!keep_on_rescan(card, board, 1, true, g.event_id, 1)) {
        board = g.event_id;
        card = GameSnapshot{};
      }
      continue;
    }
    t += 200;  // the game's own read: 404
    misses = miss_count_after(misses);
    if (reread_team_after_poll(false, true, false, gone == board)) {
      gone = board;
      asked = true;
      if (!gone_game_waits(true, misses))
        continue;
    }
    t += b.fail(false, 0, rnd >> 16);
  }
  return looks;
}

static void test_two_gone_games_back_off() {
  uint32_t shortest = 0;
  for (int listed : {2, 5}) {
    for (uint8_t misses : {0, 2, 254}) {
      int looks = gone_looks(listed, false, 60, misses, &shortest);
      CHECK(looks >= 2);  // it does keep looking
      CHECK(looks <= 16);
      CHECK(shortest >= kBackoffBaseMs / 2);
    }
  }
  CHECK_EQ(gone_looks(1, false, 60, 0, &shortest), 1);  // the only game listed: one look, then its own polls
  CHECK_EQ(gone_looks(2, true, 60, 0, &shortest), 1);   // Pick the best game stays on the best one
}

// What a failed game poll says about the game (poll_says_gone): ESPN not
// serving it under its id, or a reply the network cut short.
static void test_poll_says_gone() {
  // No reply document: only a 404 is ESPN's answer.
  CHECK(poll_says_gone(false, 404, false));
  CHECK(!poll_says_gone(false, 0, false));  // a timeout or no connection
  CHECK(!poll_says_gone(false, 500, false));
  CHECK(!poll_says_gone(false, 429, false));
  std::string live = slurp("fixtures/event_nba_live.json");
  GameSnapshot g;
  bool parsed = false;
  CHECK(parse_event(live, Sport::BASKETBALL, kPacers, g, std::string("401914123"), &parsed));
  CHECK(parsed);
  // A whole document for another game, without our team, or ESPN's own
  // "no event" body: gone, and My team reads the team again.
  CHECK(!parse_event(live, Sport::BASKETBALL, kPacers, g, std::string("401914124"), &parsed));
  CHECK(parsed);
  CHECK(poll_says_gone(true, 0, parsed));
  CHECK(!parse_event(live, Sport::BASKETBALL, kBlazers, g, std::string("401914123"), &parsed));
  CHECK(parsed && poll_says_gone(true, 0, parsed));
  CHECK(!parse_event_str("{\"code\":404,\"message\":\"No event found\"}", Sport::BASKETBALL, kPacers, g,
                         "401914123", &parsed));
  CHECK(parsed && poll_says_gone(true, 0, parsed));
  // The live document cut short, or broken JSON: not gone, so no team read
  // starts in the middle of the game, and the next poll asks again.
  for (size_t cut : {live.size() * 9 / 10, live.size() / 2, (size_t) 1}) {
    parsed = true;
    std::string part = live.substr(0, cut);
    CHECK(!parse_event(part, Sport::BASKETBALL, kPacers, g, std::string("401914123"), &parsed));
    CHECK(!parsed);
    CHECK(!poll_says_gone(true, 0, parsed));
    CHECK(!reread_team_after_poll(false, poll_says_gone(true, 0, parsed), false, false));
  }
  CHECK(!parse_event_str("{not json", Sport::BASKETBALL, kPacers, g, "401914123", &parsed));
  CHECK(!parsed);
}

static void test_cup_backoff() {
  // A cup job backs off when its last read failed or was refused.
  CHECK(cup_read_backs_off(true, true, false, false));   // the poll failed
  CHECK(cup_read_backs_off(true, true, false, true));    // the poll was refused
  CHECK(!cup_read_backs_off(true, true, true, false));   // the poll landed
  CHECK(!cup_read_backs_off(false, true, true, false));  // a good poll after a failed cup read
  CHECK(cup_read_backs_off(false, false, false, false)); // the cup read failed, no poll
  CHECK(cup_read_backs_off(true, false, false, true));   // today's scoreboard refused, no poll
  CHECK(!cup_read_backs_off(true, false, false, false)); // a clean cup read with no poll

  // A run of failed cup polls doubles from 30 s to the 10 minute cap.
  // rnd 0 is the low end of each window, half the doubled delay.
  Backoff b;
  const uint32_t plain[] = {15000, 30000, 60000, 120000, 240000, 300000, 300000};
  for (uint32_t want : plain) {
    CHECK(cup_read_backs_off(true, true, false, false));
    CHECK_EQ(b.fail(false, 0, 0), want);
  }
  CHECK_EQ(b.streak, (uint8_t) 7);
  CHECK(!b.throttled);
  // A 403 mid-run moves the rest of the run to the refusal schedule and keeps
  // it there while later reads fail plainly.
  CHECK_EQ(b.fail(true, 0, 0), 1800000u);
  CHECK(b.throttled);
  CHECK_EQ(b.fail(false, 0, 0), 1800000u);
  // A good poll starts the next run over.
  b.clear();
  CHECK_EQ(b.fail(false, 0, 0), 15000u);
  // A refused cup read with no poll starts at 5 minutes and honors
  // Retry-After.
  b.clear();
  CHECK(cup_read_backs_off(true, false, false, true));
  CHECK_EQ(b.fail(true, 0, 0), 150000u);
  CHECK_EQ(b.fail(true, 0, 0), 300000u);
  b.clear();
  CHECK_EQ(b.fail(true, 900000, 0), 900000u);
  // The streak stops counting at 255 and the wait stays at the cap.
  b.clear();
  for (int i = 0; i < 300; i++)
    b.fail(false, 0, 300000);
  CHECK_EQ(b.streak, (uint8_t) 255);
  CHECK_EQ(b.fail(false, 0, 300000), 600000u);
}


// One night of Install updates automatically, driven the way auto_update_tick_
// drives it: a look every 10 s from 2:50 to 5:10 AM, with a model of
// ESPHome's updater (http_request_update.cpp, 2026.11): a check does nothing
// with no network, a check the server fails publishes nothing, and one it
// answers publishes 3 s later. Slot minute 15.
struct NightRun {
  int64_t net_down_from{0}, net_down_to{0};      // seconds after 3:00, [from, to)
  int64_t server_down_from{0}, server_down_to{0};  // the manifest server fails, network up
  int64_t answered{0};                            // the last answer before the night, seconds after 3:00
  bool had_answer{true};
  // Results
  int checks{0}, installs{0};
  int64_t install_at{-1};
  bool install_net{false};
  bool install_fresh{false};  // the answer it went on came after 3:00 or within kAutoUpdateFreshS
};

static void run_night(NightRun &r) {
  r.checks = 0;
  r.installs = 0;
  r.install_at = -1;
  r.install_net = false;
  r.install_fresh = false;
  const int64_t t0 = 1760338800;  // a clock reading taken as 3:00:00 local
  AutoUpdateInputs in;
  in.enabled = true;
  in.clock_valid = true;
  in.today = auto_update_day(2026, 286);
  in.tried_day = auto_update_day(2026, 280);
  in.slot = 15;
  in.available = true;  // 2026.12.2 is out and was out all afternoon
  in.newer = true;
  in.answered = r.had_answer ? t0 + r.answered : 0;
  int64_t pending = 0;  // when a check's answer lands, 0 = none out
  for (int64_t s = -600; s <= 2 * 3600 + 600; s += 10) {
    const int64_t now = t0 + s;
    const bool net = !(s >= r.net_down_from && s < r.net_down_to);
    if (pending != 0 && now >= pending) {
      in.answered = pending;
      pending = 0;
    }
    int64_t local = 3 * 3600 + s;
    in.hour = (int) (local / 3600);
    in.minute = (int) (local % 3600 / 60);
    in.now = now;
    in.network = net;
    switch (auto_update_step(in)) {
      case AutoUpdateStep::CHECK:
        r.checks++;
        in.checked = now;
        if (net && !(s >= r.server_down_from && s < r.server_down_to))
          pending = now + 3;
        break;
      case AutoUpdateStep::INSTALL:
        r.installs++;
        r.install_at = s;
        r.install_net = net;
        r.install_fresh = in.answered != 0 && now - in.answered < kAutoUpdateFreshS;
        in.tried_day = in.today;
        break;
      default:
        break;
    }
  }
}

static void test_auto_update_nights() {
  // The review's night: the afternoon's answer (9:30 PM), the router down
  // from 3:15 to 3:20. Before, INSTALL ran at 3:18 with no network and the
  // night was spent. Now: nothing while it's down, a read at 3:20, the
  // install on its answer.
  NightRun a;
  a.answered = -(5 * 3600 + 1800);
  a.net_down_from = 15 * 60;
  a.net_down_to = 20 * 60;
  run_night(a);
  CHECK(a.installs == 1);
  CHECK(a.install_net);
  CHECK(a.install_fresh);
  CHECK(a.install_at >= 20 * 60 && a.install_at < 21 * 60);
  CHECK(a.checks == 1);

  // The network comes back late in the window: still tonight.
  NightRun b = a;
  b.net_down_to = 4 * 3600 + 40 * 60 - 3 * 3600;  // until 4:40
  run_night(b);
  CHECK(b.installs == 1);
  CHECK(b.install_net);
  CHECK(b.install_at >= 100 * 60 && b.install_at < 101 * 60);

  // Down all window: no read, no try, so tomorrow night is a fresh start.
  NightRun c = a;
  c.net_down_to = 3 * 3600;
  run_night(c);
  CHECK(c.installs == 0);
  CHECK(c.checks == 0);

  // The manifest server fails from 3:15 to 3:40 with the network up: asked
  // again every 10 minutes, installed on the 3:45 answer, never on the
  // afternoon's.
  NightRun d;
  d.answered = -(5 * 3600 + 1800);
  d.server_down_from = 15 * 60;
  d.server_down_to = 40 * 60;
  run_night(d);
  CHECK(d.checks == 4);  // 3:15, 3:25, 3:35, 3:45
  CHECK(d.installs == 1);
  CHECK(d.install_fresh);
  CHECK(d.install_at >= 45 * 60 && d.install_at < 46 * 60);

  // A server that never answers: a read every 10 minutes to the end of the
  // window, no install.
  NightRun e = d;
  e.server_down_to = 3 * 3600;
  run_night(e);
  CHECK(e.installs == 0);
  CHECK(e.checks == 11);  // 3:15 to 4:55

  // The scheduled check answered at 1:30, inside 2 hours of the slot: no
  // night read, the install at the panel's minute.
  NightRun f;
  f.answered = -90 * 60;
  run_night(f);
  CHECK(f.checks == 0);
  CHECK(f.installs == 1);
  CHECK(f.install_at == 15 * 60);

  // Nothing read since boot (a restart at 2 AM with no network until 3:30).
  NightRun g;
  g.had_answer = false;
  g.net_down_from = -600;
  g.net_down_to = 30 * 60;
  run_night(g);
  CHECK(g.checks == 1);
  CHECK(g.installs == 1);
  CHECK(g.install_net);
  CHECK(g.install_at >= 30 * 60 && g.install_at < 31 * 60);
}

static void test_auto_update() {
  CHECK(version_newer("2026.10.0", "1.5.5"));
  CHECK(version_newer("1.5.6", "1.5.5"));
  CHECK(version_newer("1.10.0", "1.9.9"));
  CHECK(version_newer("2026.10.1", "2026.10.0"));
  CHECK(!version_newer("1.5.5", "1.5.5"));
  CHECK(!version_newer("1.5.5", "2026.10.0"));  // a test build ahead of the release
  CHECK(!version_newer("", "1.5.5"));
  CHECK(!version_newer("v1.5.6", "1.5.5"));
  CHECK(version_newer("1.5.5.1", "1.5.5"));
  CHECK(!version_newer("1.5.5-beta", "1.5.5"));
  // Betas carry the next release's number: the release is newer than its
  // own betas, so a panel that turns Follow beta off gets it.
  CHECK(version_newer("2026.11.0", "2026.11.0-beta.812"));
  CHECK(!version_newer("2026.11.0-beta.812", "2026.11.0"));
  CHECK(version_newer("2026.11.0-beta.813", "2026.11.0-beta.812"));
  CHECK(!version_newer("2026.11.0-beta.812", "2026.11.0-beta.812"));
  CHECK(!version_newer("2026.11.0-beta.811", "2026.11.0-beta.812"));
  CHECK(version_newer("2026.11.1-beta.5", "2026.11.0"));
  CHECK(!version_newer("2026.11.0", "2026.11.1-beta.5"));
  CHECK(version_newer("2026.12.0", "2026.11.1-beta.5"));

  CHECK(auto_update_slot(0, 0) == 0);
  CHECK(auto_update_slot(0xA9, 0x94) == (0xA994 % 60));
  for (int i = 0; i < 256; i++)
    CHECK(auto_update_slot(0x12, (uint8_t) i) < kAutoUpdateSpreadMinutes);
  CHECK(auto_update_day(2026, 286) != auto_update_day(2026, 287));
  CHECK(auto_update_day(2026, 365) != auto_update_day(2027, 1));

  // 3:20 AM, slot minute 15, network up, tonight's read answered a minute
  // ago, a newer release out
  const int64_t three_twenty = 1760343600;  // a clock reading taken as 3:20:00 local
  AutoUpdateInputs in;
  in.enabled = true;
  in.clock_valid = true;
  in.hour = 3;
  in.minute = 20;
  in.today = auto_update_day(2026, 286);
  in.tried_day = auto_update_day(2026, 280);
  in.slot = 15;
  in.network = true;
  in.now = three_twenty;
  in.checked = three_twenty - 64;
  in.answered = three_twenty - 60;
  in.available = true;
  in.newer = true;
  CHECK(auto_update_step(in) == AutoUpdateStep::INSTALL);

  AutoUpdateInputs t = in;
  t.enabled = false;  // off: nothing, ever
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t = in;
  t.clock_valid = false;
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t = in;
  t.live = true;
  CHECK(auto_update_step(t) == AutoUpdateStep::WAIT_GAME);
  t.hour = 5;  // the game ran past the window: not tonight
  t.minute = 0;
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t = in;
  t.tried_day = in.today;  // tried tonight already (failed, or cut off)
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t.today = auto_update_day(2026, 287);  // the next night it goes again
  t.now += 24 * 3600;
  t.checked = t.now - 64;
  t.answered = t.now - 60;
  CHECK(auto_update_step(t) == AutoUpdateStep::INSTALL);
  t = in;
  t.minute = 14;  // before this panel's minute
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t = in;
  t.hour = 2;
  t.minute = 59;
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t.hour = 4;  // the second hour still counts
  t.minute = 59;
  CHECK(auto_update_step(t) == AutoUpdateStep::INSTALL);
  t.hour = 5;
  t.minute = 0;
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t.hour = 15;  // 3 PM is not 3 AM
  t.minute = 30;
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t = in;
  t.answered = 0;  // nothing read since boot
  t.checked = 0;
  CHECK(auto_update_step(t) == AutoUpdateStep::CHECK);
  t = in;
  t.answered = three_twenty - 6 * 3600 + 600;  // the afternoon's answer, 5 h 50 min old
  t.checked = 0;
  CHECK(auto_update_step(t) == AutoUpdateStep::CHECK);
  t.answered = three_twenty - kAutoUpdateFreshS;  // exactly 2 hours old: read again
  CHECK(auto_update_step(t) == AutoUpdateStep::CHECK);
  t.answered = three_twenty - kAutoUpdateFreshS + 1;  // just inside 2 hours: spares the read
  CHECK(auto_update_step(t) == AutoUpdateStep::INSTALL);
  t = in;
  t.answered = three_twenty - 3 * 3600;  // stale, and tonight's read is out
  t.checked = three_twenty - 5;
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t.checked = three_twenty - kAutoUpdateRecheckS + 1;  // no answer yet, 9:59 on
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t.checked = three_twenty - kAutoUpdateRecheckS;  // 10 minutes with no answer: ask again
  CHECK(auto_update_step(t) == AutoUpdateStep::CHECK);
  t = in;
  t.network = false;  // a fresh answer, but nothing can download it now
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t.answered = 0;  // nor read the manifest
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t = in;
  t.answered = three_twenty + 3600;  // the clock went back past the answer: not fresh
  t.checked = 0;
  CHECK(auto_update_step(t) == AutoUpdateStep::CHECK);
  t = in;
  t.available = false;
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);
  t = in;
  t.newer = false;  // a different version, but not a newer one
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);

  // Beta channel versions: the build number after "-beta." is the next part.
  CHECK(version_newer("2026.10.0-beta.813", "2026.10.0-beta.812"));
  CHECK(!version_newer("2026.10.0-beta.812", "2026.10.0-beta.812"));
  CHECK(!version_newer("2026.10.0-beta.811", "2026.10.0-beta.812"));
  // A panel on a release with Follow beta on takes the next release's betas,
  // never a beta of the release it already runs (older code).
  CHECK(!version_newer("2026.10.0-beta.812", "2026.10.0"));
  CHECK(version_newer("2026.10.1-beta.812", "2026.10.0"));
  CHECK(version_newer("2026.10.1-beta.900", "2026.10.0-beta.950"));
  CHECK(version_newer("2026.10.0-beta.1000", "2026.10.0-beta.999"));
  CHECK(!version_newer("2026.10.0-beta.", "2026.10.0"));
  CHECK(!version_newer("2026.10.0-dev", "2026.10.0"));

  // Follow beta switched while a check ran: its result names the other
  // channel's folder (the updater joins the manifest's relative ota path to
  // the folder it read). The two folders don't share a prefix either way.
  const char *rel = "https://install.gameday-scoreboard.com/firmware/moonhub75/manifest.json";
  const char *beta = "https://install.gameday-scoreboard.com/firmware/moonhub75-beta/manifest.json";
  const std::string rel_bin = "https://install.gameday-scoreboard.com/firmware/moonhub75/gameday-esp32s3.ota.bin";
  const std::string beta_bin = "https://install.gameday-scoreboard.com/firmware/moonhub75-beta/gameday-esp32s3.ota.bin";
  CHECK(firmware_from_source(rel_bin, rel));
  CHECK(firmware_from_source(beta_bin, beta));
  CHECK(!firmware_from_source(beta_bin, rel));
  CHECK(!firmware_from_source(rel_bin, beta));
  CHECK(!firmware_from_source("https://install.gameday-scoreboard.com/firmware/waveshare/gameday-esp32s3.ota.bin", rel));
  CHECK(firmware_from_source("", rel));  // nothing read yet
  CHECK(firmware_from_source(rel_bin, nullptr));

  // A release that rolled back here: skipped every night, live game or not.
  t = in;
  t.failed = true;
  CHECK(auto_update_step(t) == AutoUpdateStep::SKIP_FAILED);
  t.live = true;
  CHECK(auto_update_step(t) == AutoUpdateStep::SKIP_FAILED);
  t.live = false;
  t.today = auto_update_day(2026, 293);  // a week later, still skipped
  t.now += 7 * 24 * 3600;
  t.checked = t.now - 64;
  t.answered = t.now - 60;
  CHECK(auto_update_step(t) == AutoUpdateStep::SKIP_FAILED);
  t.answered = t.now - 7 * 24 * 3600;  // nothing to say before tonight's read is back
  CHECK(auto_update_step(t) == AutoUpdateStep::IDLE);

  test_auto_update_nights();

  // A rollback after the new firmware restarted in its first minute counts
  // against the release only when the firmware restarted itself: a crash or
  // a watchdog. A power cut, a brownout or a power glitch is the supply's.
  CHECK(!rollback_counts(kResetPowerOn));
  CHECK(!rollback_counts(kResetBrownout));
  CHECK(!rollback_counts(kResetPowerGlitch));
  CHECK(rollback_counts(kResetPanic));
  CHECK(rollback_counts(kResetTaskWdt));
  CHECK(rollback_counts(kResetIntWdt));
  CHECK(rollback_counts(kResetWdt));
  CHECK(rollback_counts(kResetSoftware));
  {
    // The brownout night through the boot mark: the new image was written
    // (a clean restart into it), then a brownout in its first minute and the
    // bootloader put 2026.12.1 back. Not marked failed, so tonight's try
    // goes ahead again.
    UpdateMark m{};
    update_mark_set(m.installing, "2026.12.2");
    m.written = 1;
    CHECK(update_mark_boot(m, "2026.12.1", rollback_counts(kResetBrownout)) == UpdateOutcome::NOT_INSTALLED);
    CHECK(m.failed[0] == '\0');
    CHECK(!update_failed_here(m, "2026.12.2"));
    // The same night with a crash instead: the release is skipped.
    UpdateMark c{};
    update_mark_set(c.installing, "2026.12.2");
    c.written = 1;
    CHECK(update_mark_boot(c, "2026.12.1", rollback_counts(kResetPanic)) == UpdateOutcome::ROLLED_BACK);
    CHECK(update_failed_here(c, "2026.12.2"));
  }
}

static void test_update_nudge() {
  CHECK(update_important("Important: scores show again after an ESPN change."));
  CHECK(update_important("  Important: scores show again"));
  CHECK(!update_important("Scores show again. Important: none"));
  CHECK(!update_important("important: lower case is a plain release"));
  CHECK(!update_important("Development build"));
  CHECK(!update_important(""));
  CHECK(std::string(update_nudge_text(false)) == "Update ready: open the Game Day app");
  CHECK(std::string(update_nudge_text(true)) == "Important update ready: open the Game Day app");

  UpdateNudgeInputs in;
  in.waiting = true;
  in.clock_valid = true;
  in.hour = 17;
  in.today = auto_update_day(2026, 301);
  in.now = 1000000;
  UpdateNudgeInputs t = in;
  UpdateNudgeDay d;

  // Not before 5 PM: the day's hour hasn't started.
  t.hour = 16;
  CHECK(!update_nudge_on(t, d));
  CHECK_EQ(d.day, 0);
  // A live game or a dark screen at 5 PM holds the start back.
  t.hour = 17;
  t.live = true;
  CHECK(!update_nudge_on(t, d));
  t.live = false;
  t.dark = true;
  CHECK(!update_nudge_on(t, d));
  CHECK_EQ(d.day, 0);
  // So does a page with no ticker: After the game's, or a golf round's.
  t.dark = false;
  t.covered = true;
  CHECK(!update_nudge_on(t, d));
  CHECK_EQ(d.day, 0);
  {
    // Game days only: off from the last final, on at 6:45 for a 7 PM game.
    // It says so for the 15 minutes before the game, and not under it.
    UpdateNudgeInputs g = in;
    UpdateNudgeDay day;
    g.dark = true;
    for (int s = 0; s < 105 * 60; s += 10) {
      g.now = in.now + s;
      CHECK(!update_nudge_on(g, day));
    }
    CHECK_EQ(day.day, 0);
    g.hour = 18;
    g.dark = false;
    g.now = in.now + 105 * 60;
    CHECK(update_nudge_on(g, day));
    g.now += 14 * 60;
    CHECK(update_nudge_on(g, day));
    g.live = true;
    CHECK(!update_nudge_on(g, day));
  }
  // It starts the first time it may show and runs an hour.
  t.covered = false;
  t.now = in.now + 600;
  CHECK(update_nudge_on(t, d));
  CHECK_EQ(d.day, in.today);
  CHECK_EQ(d.since, in.now + 600);
  t.now += 30 * 60;
  CHECK(update_nudge_on(t, d));
  // A live game inside the hour hides it, and the hour keeps running.
  t.live = true;
  CHECK(!update_nudge_on(t, d));
  CHECK_EQ(d.since, in.now + 600);
  t.live = false;
  t.covered = true;  // and another page
  CHECK(!update_nudge_on(t, d));
  CHECK_EQ(d.since, in.now + 600);
  t.covered = false;
  CHECK(update_nudge_on(t, d));
  t.now = in.now + 600 + kUpdateNudgeS - 1;
  CHECK(update_nudge_on(t, d));
  // Once the hour is up it waits for tomorrow, even at 9 PM.
  t.now = in.now + 600 + kUpdateNudgeS;
  CHECK(!update_nudge_on(t, d));
  t.hour = 21;
  t.now += 3 * 3600;
  CHECK(!update_nudge_on(t, d));
  // The next day it starts again at 5 PM, not past midnight.
  t.today = in.today + 1;
  t.hour = 0;
  t.now = in.now + 8 * 3600;
  CHECK(!update_nudge_on(t, d));
  t.hour = 17;
  t.now = in.now + 24 * 3600;
  CHECK(update_nudge_on(t, d));
  CHECK_EQ(d.day, in.today + 1);
  // A clock set back inside the hour hides it rather than stretching it.
  t.now = in.now + 24 * 3600 - 10;
  CHECK(!update_nudge_on(t, d));

  // Nothing waiting, Install updates automatically on, or no clock: never,
  // and the day's hour isn't used up.
  UpdateNudgeDay fresh;
  t = in;
  t.waiting = false;
  CHECK(!update_nudge_on(t, fresh));
  t = in;
  t.auto_on = true;
  CHECK(!update_nudge_on(t, fresh));
  t = in;
  t.clock_valid = false;
  CHECK(!update_nudge_on(t, fresh));
  CHECK_EQ(fresh.day, 0);
  CHECK_EQ(fresh.since, 0);  // /gameday/state leaves update_shown out until it shows
  CHECK(update_nudge_on(in, fresh));
  CHECK_EQ(fresh.since, in.now);
}

static void test_update_schedule() {
  const uint32_t six_h = 6u * 3600u * 1000u;
  // Boot, Wi-Fi and clock up at 6 s, the scan still reading: not yet.
  UpdateScheduleInputs in;
  in.network = true;
  in.clock = true;
  in.reading = true;
  in.now_ms = 6000;
  in.every_ms = six_h;
  CHECK(!update_check_due(in));
  // Board ready at 13.8 s but the scan's last reads and the logos still run.
  in.board_ready = true;
  in.now_ms = 13832;
  CHECK(!update_check_due(in));
  in.reading = false;
  in.logos = true;
  CHECK(!update_check_due(in));
  // Nothing reading, nothing downloading: the first check.
  in.logos = false;
  CHECK(update_check_due(in));
  // Each condition alone holds it back.
  UpdateScheduleInputs t = in;
  t.clock = false;
  CHECK(!update_check_due(t));
  t = in;
  t.board_ready = false;
  CHECK(!update_check_due(t));
  t = in;
  t.network = false;
  CHECK(!update_check_due(t));
  // Two minutes after boot it checks whatever else is going on...
  t = in;
  t.board_ready = false;
  t.clock = false;
  t.reading = true;
  t.logos = true;
  t.now_ms = 119999;
  CHECK(!update_check_due(t));
  t.now_ms = 120000;
  CHECK(update_check_due(t));
  // ...but never with no network, when the updater would skip it.
  t.network = false;
  t.now_ms = 600000;
  CHECK(!update_check_due(t));
  // After the first check, every six hours, busy or not.
  t = in;
  t.last_ms = 20000;
  t.reading = true;
  t.now_ms = 20000 + six_h - 1;
  CHECK(!update_check_due(t));
  t.now_ms = 20000 + six_h;
  CHECK(update_check_due(t));
  // And across millis() wrapping at 49.7 days.
  t.last_ms = 0xFFFFFFFFu - 1000u;
  t.now_ms = six_h - 1002u;
  CHECK(!update_check_due(t));
  t.now_ms = six_h - 1001u;
  CHECK(update_check_due(t));
  // A quiet moment doesn't bring the next check forward.
  t.reading = false;
  t.now_ms = t.last_ms + 5000u;
  CHECK(!update_check_due(t));
  // The fallback check at 120 s ran with no clock: again once the clock is
  // set, but not while that check may still run (the 30 s watchdog).
  CHECK(!update_check_again_due(true, true, true, 120000 + 29999, 120000));
  CHECK(update_check_again_due(true, true, true, 120000 + 30000, 120000));
  CHECK(!update_check_again_due(true, false, true, 600000, 120000));  // still no clock
  CHECK(!update_check_again_due(true, true, false, 600000, 120000));  // no network
  CHECK(!update_check_again_due(false, true, true, 600000, 120000));  // the first check had the clock
}

static void test_update_check() {
  // Running until the updater says something or a minute is up.
  UpdateCheck c = UpdateCheck::RUNNING;
  CHECK(update_check_next(c, false, 59999) == UpdateCheck::RUNNING);
  CHECK(update_check_next(c, true, 0) == UpdateCheck::FAILED);
  CHECK(update_check_next(c, false, 60000) == UpdateCheck::FAILED);
  // An error from an install or the panel's own check is no failed tap.
  CHECK(update_check_next(UpdateCheck::DONE, true, 0) == UpdateCheck::DONE);
  // An answer ends it, and a later one takes back a failed check.
  CHECK(update_check_published(UpdateCheck::RUNNING, false, true) == UpdateCheck::DONE);
  CHECK(update_check_published(UpdateCheck::FAILED, false, true) == UpdateCheck::DONE);
  // Follow beta forgetting a release, and a failed install's "available", aren't answers.
  CHECK(update_check_published(UpdateCheck::RUNNING, false, false) == UpdateCheck::RUNNING);
  CHECK(update_check_published(UpdateCheck::FAILED, true, true) == UpdateCheck::FAILED);
  CHECK(update_check_word(UpdateCheck::DONE) == nullptr);
  CHECK(std::string(update_check_word(UpdateCheck::RUNNING)) == "checking");
  CHECK(std::string(update_check_word(UpdateCheck::FAILED)) == "failed");
}

static void test_update_mark() {
  UpdateMark m{};
  CHECK(update_mark_boot(m, "2026.10.0", false) == UpdateOutcome::NONE);
  CHECK(!update_failed_here(m, "2026.10.0"));
  CHECK(!update_failed_here(m, ""));

  // Installed and running it: settled only once the boot is good.
  update_mark_set(m.installing, "2026.10.1");
  CHECK(update_mark_boot(m, "2026.10.1", false) == UpdateOutcome::PENDING);
  CHECK_EQ(std::string(m.installing), std::string("2026.10.1"));
  CHECK(m.failed[0] == '\0');
  // The bootloader's flag can be left over from an older rollback; running
  // the new version still means it took.
  CHECK(update_mark_boot(m, "2026.10.1", true) == UpdateOutcome::PENDING);

  // Rolled back: the image was written and the panel restarted into it,
  // and the old firmware boots and remembers the version.
  m = UpdateMark{};
  update_mark_set(m.installing, "2026.10.1");
  m.written = 1;
  CHECK(update_mark_boot(m, "2026.10.0", true) == UpdateOutcome::ROLLED_BACK);
  CHECK(m.written == 0);
  CHECK(m.installing[0] == '\0');
  CHECK_EQ(std::string(m.failed), std::string("2026.10.1"));
  CHECK(update_failed_here(m, "2026.10.1"));
  CHECK(!update_failed_here(m, "2026.10.2"));  // a later release still installs
  CHECK(!update_failed_here(m, "2026.10.1.1"));
  // Later boots keep it while the panel stays behind it.
  CHECK(update_mark_boot(m, "2026.10.0", true) == UpdateOutcome::NONE);
  CHECK(update_failed_here(m, "2026.10.1"));

  // A manual install of it that takes, or anything newer, drops it.
  UpdateMark k = m;
  CHECK(update_mark_boot(k, "2026.10.1", false) == UpdateOutcome::NONE);
  CHECK(k.failed[0] == '\0');
  k = m;
  update_mark_set(k.installing, "2026.10.2");
  CHECK(update_mark_boot(k, "2026.10.2", false) == UpdateOutcome::PENDING);
  CHECK(k.failed[0] == '\0');
  // A later release that rolls back too replaces it.
  k = m;
  update_mark_set(k.installing, "2026.10.2");
  k.written = 1;
  CHECK(update_mark_boot(k, "2026.10.0", true) == UpdateOutcome::ROLLED_BACK);
  CHECK_EQ(std::string(k.failed), std::string("2026.10.2"));

  // A crash partway through a download on a panel whose bootloader still
  // flags an old rollback: the image was never written, so it isn't this
  // release's failure.
  m = UpdateMark{};
  update_mark_set(m.installing, "2026.10.1");
  CHECK(update_mark_boot(m, "2026.10.0", true) == UpdateOutcome::NOT_INSTALLED);
  CHECK(m.failed[0] == 0);

  // Still on the old firmware with no rollback (power cut mid-download): not a failure.
  m = UpdateMark{};
  update_mark_set(m.installing, "2026.10.1");
  CHECK(update_mark_boot(m, "2026.10.0", false) == UpdateOutcome::NOT_INSTALLED);
  CHECK(m.installing[0] == '\0');
  CHECK(m.failed[0] == '\0');

  // A rollback from a version that isn't newer (a manual downgrade) is
  // nothing automatic installs anyway.
  m = UpdateMark{};
  update_mark_set(m.installing, "1.5.5");
  m.written = 1;
  CHECK(update_mark_boot(m, "2026.10.0", true) == UpdateOutcome::ROLLED_BACK);
  CHECK(m.failed[0] == '\0');

  // A release ranks above its own betas, so a beta of the release a panel
  // runs is a downgrade too: its rollback isn't kept. A beta of the next
  // release, the one Follow beta offers, is.
  m = UpdateMark{};
  update_mark_set(m.installing, "2026.11.2-beta.1");
  m.written = 1;
  CHECK(update_mark_boot(m, "2026.11.2", true) == UpdateOutcome::ROLLED_BACK);
  CHECK(m.failed[0] == '\0');
  m = UpdateMark{};
  update_mark_set(m.installing, "2026.11.3-beta.1300");
  m.written = 1;
  CHECK(update_mark_boot(m, "2026.11.2", true) == UpdateOutcome::ROLLED_BACK);
  CHECK(update_failed_here(m, "2026.11.3-beta.1300"));
  CHECK(!update_failed_here(m, "2026.11.3-beta.1301"));
  // Once the release it was building toward is out, the beta is behind it.
  CHECK(update_mark_boot(m, "2026.11.3", false) == UpdateOutcome::NONE);
  CHECK(m.failed[0] == '\0');

  // Beta versions fit, a longer string is cut and still ends.
  m = UpdateMark{};
  update_mark_set(m.installing, "2026.10.0-beta.812");
  m.written = 1;
  CHECK(update_mark_boot(m, "2026.10.0-beta.811", true) == UpdateOutcome::ROLLED_BACK);
  CHECK(update_failed_here(m, "2026.10.0-beta.812"));
  CHECK(!update_failed_here(m, "2026.10.0-beta.813"));
  update_mark_set(m.installing, std::string(40, '9'));
  CHECK_EQ(strlen(m.installing), kUpdateVersionLen - 1);
  // Flash that holds garbage with no end still reads as a string.
  memset(m.failed, '7', sizeof(m.failed));
  m.installing[0] = '\0';
  update_mark_boot(m, "1.0", false);
  CHECK(strlen(m.failed) < kUpdateVersionLen);
}

// Every byte of a panel_text() result is printable ASCII or part of a Latin-1
// character the fonts list (U+00A1 to U+00FF without the soft hyphen), the
// only glyphs the panel's fonts carry.
static bool panel_drawable(const std::string &s) {
  for (size_t i = 0; i < s.size(); i++) {
    const uint8_t c = (uint8_t) s[i];
    if (c >= 0x20 && c < 0x7F)
      continue;
    if ((c == 0xC2 || c == 0xC3) && i + 1 < s.size() && ((uint8_t) s[i + 1] & 0xC0) == 0x80) {
      if (c == 0xC2 && ((uint8_t) s[i + 1] < 0xA1 || (uint8_t) s[i + 1] == 0xAD))
        return false;
      i++;
      continue;
    }
    return false;
  }
  return true;
}

// A panel that was off when it restarted itself comes back off, and any other
// start lights it (gameday.cpp, asleep_at_boot).
static void test_boot_dark() {
  const int64_t now = 1792000000;
  const uint32_t build_a = 111, build_b = 222;
  const auto off_then = [&](int reason, bool off) {
    BootLog log{};
    boot_log_start(log, kResetPowerOn, build_a, now);
    boot_log_planned(log, off);
    return boot_log_dark(log, reason);
  };
  CHECK(off_then(kResetSoftware, true));
  CHECK(off_then(kResetWdt, true));  // esp_restart() on the S3, now and then
  CHECK(!off_then(kResetSoftware, false));
  for (int reason : {kResetPowerOn, kResetBrownout, kResetPowerGlitch, kResetPanic, kResetTaskWdt, kResetUsb})
    CHECK(!off_then(reason, true));

  // A crash that never got to shut down lights it, though it was off.
  BootLog log{};
  boot_log_start(log, kResetPowerOn, build_a, now);
  CHECK(!boot_log_dark(log, kResetSoftware));
  // The nightly update's new build stays off too, and so does each restart of
  // a long Wi-Fi outage. One that crashes in between lights.
  boot_log_planned(log, true);
  CHECK(boot_log_dark(log, kResetSoftware));
  CHECK(boot_log_start(log, kResetSoftware, build_b, now) == Restart::UPDATE);
  CHECK(!boot_log_dark(log, kResetSoftware));  // used once
  CHECK(!boot_log_dark(log, kResetPanic));
  boot_log_planned(log, true);
  CHECK(boot_log_dark(log, kResetSoftware));
  // Noise in RTC memory is nothing.
  memset(&log, 0xA5, sizeof(log));
  CHECK(!boot_log_dark(log, kResetSoftware));
}

static void test_boot_log() {
  const int64_t now = 1792000000;  // 2026-10-16
  const uint32_t build_a = 111, build_b = 222;
  // RTC memory after a power cut is noise; the log starts over.
  BootLog log;
  memset(&log, 0xA5, sizeof(log));
  CHECK(!boot_log_valid(log));
  CHECK(boot_log_start(log, kResetPowerOn, build_a, 0) == Restart::POWER);
  CHECK(boot_log_valid(log));
  CHECK_EQ(log.boots, 1u);
  CHECK_EQ((int) log.fault, 0);
  CHECK_EQ(boot_log_fault_ago(log, now, 50), (int64_t) -1);

  // A crash: kept, and as old as the uptime while it's this start.
  CHECK(boot_log_start(log, kResetPanic, build_a, now) == Restart::CRASH);
  CHECK_EQ(log.boots, 2u);
  CHECK(log.fault == (uint8_t) Restart::CRASH);
  CHECK_EQ(boot_log_fault_ago(log, now + 600, 600), (int64_t) 600);
  // The owner presses Reboot: the start says restart, the crash stays.
  boot_log_planned(log, false);
  CHECK(boot_log_start(log, kResetSoftware, build_a, now + 3600) == Restart::RESTART);
  CHECK(log.fault == (uint8_t) Restart::CRASH);
  CHECK_EQ(boot_log_fault_ago(log, now + 7200, 3600), (int64_t) 7200);
  // Without a clock, an earlier fault's age isn't known.
  CHECK_EQ(boot_log_fault_ago(log, 0, 3600), (int64_t) -1);

  // The S3 sometimes reports esp_restart() as a watchdog; the mark says not.
  boot_log_planned(log, false);
  CHECK(boot_log_start(log, kResetWdt, build_a, now) == Restart::RESTART);
  CHECK(boot_log_start(log, kResetWdt, build_a, now) == Restart::WATCHDOG);  // unmarked
  CHECK(log.fault == (uint8_t) Restart::WATCHDOG);

  // A planned restart into a different build is an update, either way.
  boot_log_planned(log, false);
  CHECK(boot_log_start(log, kResetSoftware, build_b, now) == Restart::UPDATE);
  boot_log_planned(log, false);
  CHECK(boot_log_start(log, kResetWdt, build_a, now) == Restart::UPDATE);
  // An unmarked software reset is still a restart, and the mark is used once.
  CHECK(boot_log_start(log, kResetSoftware, build_b, now) == Restart::RESTART);
  CHECK_EQ((int) log.planned, 0);

  // A brownout at a start with no clock yet gets its time once it's set.
  CHECK(boot_log_start(log, kResetBrownout, build_b, 0) == Restart::BROWNOUT);
  CHECK_EQ(log.fault_at, (int64_t) 0);
  boot_log_clock(log, 1000);  // not a real time
  CHECK_EQ(log.fault_at, (int64_t) 0);
  boot_log_clock(log, now);
  CHECK_EQ(log.fault_at, (int64_t) now);
  boot_log_clock(log, now + 5);  // only the first
  CHECK_EQ(log.fault_at, (int64_t) now);
  CHECK(boot_log_start(log, kResetSoftware, build_b, now + 60) == Restart::RESTART);
  boot_log_clock(log, now + 60);  // not this start's fault
  CHECK_EQ(log.fault_at, (int64_t) now);
  CHECK_EQ(boot_log_fault_ago(log, now + 90, 30), (int64_t) 90);
  CHECK(boot_log_start(log, kResetPowerGlitch, build_b, now) == Restart::BROWNOUT);

  // Power: a log that survived it is cleared anyway, faults and all.
  CHECK(boot_log_start(log, kResetPowerOn, build_b, now) == Restart::POWER);
  CHECK_EQ(log.boots, 1u);
  CHECK_EQ((int) log.fault, 0);
  // A flipped bit and the log starts over.
  CHECK(boot_log_start(log, kResetPanic, build_b, now) == Restart::CRASH);
  log.boots ^= 4;
  CHECK(!boot_log_valid(log));
  CHECK_EQ(boot_log_fault_ago(log, now, 10), (int64_t) -1);
  CHECK(boot_log_start(log, kResetSoftware, build_b, now) == Restart::RESTART);
  CHECK_EQ(log.boots, 1u);
  CHECK_EQ((int) log.fault, 0);
  memset(&log, 0, sizeof(log));
  boot_log_planned(log, false);  // no effect on an invalid log
  CHECK(!boot_log_valid(log));

  CHECK(classify_restart(kResetTaskWdt, true, false) == Restart::WATCHDOG);
  CHECK(classify_restart(kResetIntWdt, false, false) == Restart::WATCHDOG);
  CHECK(classify_restart(kResetCpuLockup, false, false) == Restart::CRASH);
  CHECK(classify_restart(kResetUsb, false, false) == Restart::USB);
  CHECK(classify_restart(kResetExternal, false, false) == Restart::POWER);
  CHECK(classify_restart(kResetDeepSleep, false, false) == Restart::OTHER);
  CHECK(classify_restart(99, false, false) == Restart::OTHER);
  // RTC records: power and the reset button forget them; the nightly
  // update's restart (a software reset, or the S3's watchdog stand-in for
  // one), a crash, a watchdog and a brownout keep them.
  CHECK(!rtc_state_kept(kResetPowerOn));
  CHECK(!rtc_state_kept(kResetExternal));
  CHECK(rtc_state_kept(kResetSoftware));
  CHECK(rtc_state_kept(kResetWdt));
  CHECK(rtc_state_kept(kResetPanic));
  CHECK(rtc_state_kept(kResetTaskWdt));
  CHECK(rtc_state_kept(kResetBrownout));
  CHECK(rtc_state_kept(kResetUsb));
  CHECK(rtc_state_kept(kResetUnknown));
  CHECK_EQ(std::string(restart_key(Restart::BROWNOUT)), std::string("brownout"));
  CHECK_EQ(std::string(restart_key(Restart::OTHER)), std::string("other"));
}

static void test_health_json() {
  Health h{};
  h.uptime_s = 7260;
  h.start = Restart::RESTART;
  h.boots = 3;
  h.fault = Restart::BROWNOUT;
  h.fault_ago = 9000;
  h.heap_kb = 143.24f;
  h.block_kb = 40.0f;
  h.psram_kb = 4100.5f;
  h.wifi = true;
  h.rssi = -58;
  h.espn_status = 200;
  h.espn_ago = 9;
  h.version = "2026.10.0";
  h.built = 1792285260;  // 2026-10-18 1:01 AM UTC
  h.channel = "beta";
  char buf[512];
  int n = health_json(buf, sizeof(buf), h);
  CHECK(n > 0 && n < (int) sizeof(buf));
  CHECK_EQ(std::string(buf),
           std::string("{\"up\":7260,\"start\":\"restart\",\"boots\":3,\"fault\":\"brownout\",\"fault_ago\":9000,"
                       "\"heap_kb\":143.2,\"block_kb\":40.0,\"psram_kb\":4100.5,\"rssi\":-58,\"espn\":200,"
                       "\"espn_ago\":9,\"espn_out\":0,\"version\":\"2026.10.0\",\"built\":1792285260,"
                       "\"channel\":\"beta\"}"));
  // Parses, and the optional keys go when they mean nothing.
  JsonDocument doc;
  CHECK(!deserializeJson(doc, buf));
  CHECK_EQ(doc["rssi"].as<int>(), -58);
  h.fault_ago = -1;
  h.wifi = false;
  h.espn_ago = -1;
  health_json(buf, sizeof(buf), h);
  doc.clear();
  CHECK(!deserializeJson(doc, buf));
  CHECK_EQ(std::string(doc["fault"].as<const char *>()), std::string("brownout"));
  CHECK(doc["fault_ago"].isNull());
  CHECK(doc["rssi"].isNull());
  CHECK(doc["espn"].isNull());
  h.fault = Restart::NONE;
  h.espn_status = 0;  // no answer
  h.espn_ago = 30;
  h.espn_out = 90;
  health_json(buf, sizeof(buf), h);
  doc.clear();
  CHECK(!deserializeJson(doc, buf));
  CHECK(doc["fault"].isNull());
  CHECK_EQ(doc["espn"].as<int>(), 0);
  CHECK_EQ(doc["espn_ago"].as<int>(), 30);
  CHECK_EQ(doc["espn_out"].as<int>(), 90);
}

static void test_read_age() {
  CHECK_EQ(read_age_s(0, 0), -1);
  CHECK_EQ(read_age_s(0, 90000), -1);
  CHECK_EQ(read_age_s(5000, 5000), 0);  // recorded this very millisecond
  CHECK_EQ(read_age_s(5000, 5999), 0);
  CHECK_EQ(read_age_s(5000, 6000), 1);
  CHECK_EQ(read_age_s(1, 3600001), 3600);
  // millis() starts over at 4,294,967,296: 296 ms before it to 9,704 after
  CHECK_EQ(read_age_s(4294967000u, 9704), 10);
  // 30 days, past what a signed difference holds
  CHECK_EQ(read_age_s(1000, 2592001000u), 2592000);
}

// The weather's "tries again in" countdown. The cached state document is
// built once, with a failure 60 s old and a 600 s wait; the ages object is
// built fresh for each answer, so 300 s later with no rebuild its wait has
// dropped by those 300 s.
static void test_backoff_wait() {
  CHECK_EQ(backoff_wait_s(0, 600000, 70000), 0u);  // no failure
  CHECK_EQ(backoff_wait_s(10000, 600000, 70000), 540u);
  CHECK_EQ(backoff_wait_s(10000, 600000, 370000), 240u);
  CHECK_EQ(backoff_wait_s(10000, 600000, 609999), 0u);  // under a second left
  CHECK_EQ(backoff_wait_s(10000, 600000, 610000), 0u);  // the wait is over
  CHECK_EQ(backoff_wait_s(10000, 600000, 4000000), 0u);
  // millis() starts over at 4,294,967,296: a failure 296 ms before it, 9,704 ms after
  CHECK_EQ(backoff_wait_s(4294967000u, 600000, 9704), 590u);

  char at_build[152], later[152];
  ages_json(at_build, sizeof(at_build), -1, backoff_wait_s(10000, 600000, 70000), -1, 0);
  ages_json(later, sizeof(later), -1, backoff_wait_s(10000, 600000, 370000), -1, 0);
  JsonDocument doc;
  CHECK(!deserializeJson(doc, at_build));
  CHECK_EQ(doc["wx_wait_s"].as<int>(), 540);
  doc.clear();
  CHECK(!deserializeJson(doc, later));
  CHECK_EQ(doc["wx_wait_s"].as<int>(), 240);
  CHECK_EQ(doc["fl_wait_s"].as<int>(), 0);

  // Every number at its widest fits the firmware's 152-byte buffer.
  char wide[152];
  const int n = ages_json(wide, sizeof(wide), INT32_MIN, UINT32_MAX, INT32_MIN, UINT32_MAX, INT32_MIN, INT32_MIN);
  CHECK_EQ(n, 144);
  doc.clear();
  CHECK(!deserializeJson(doc, wide));
  CHECK_EQ(doc["wx_wait_s"].as<uint32_t>(), UINT32_MAX);
  CHECK_EQ(doc["ufc_read_s"].as<int32_t>(), INT32_MIN);
}

static void test_heat_guard() {
  HeatGuard g;
  CHECK(!g.feed(NAN));
  CHECK(std::isnan(g.last_c));
  CHECK(!g.feed(60.0f));
  CHECK(!g.hot);
  // The thermometer goes up at kHotC and stays up between the two limits,
  // however long.
  CHECK(!g.feed(kHotC - 0.1f));
  CHECK(g.feed(kHotC));
  CHECK(g.hot);
  CHECK(!g.feed(kHotC + 10));
  CHECK(!g.feed(kCoolC + 1));
  CHECK(!g.feed(kCoolC));
  CHECK(g.hot);
  // Down once it reads under kCoolC
  CHECK(g.feed(kCoolC - 0.1f));
  CHECK(!g.hot);
  CHECK(!g.feed(20.0f));
  CHECK(g.last_c == 20.0f);
  // A NAN in between changes nothing
  CHECK(g.feed(kHotC));
  CHECK(!g.feed(NAN));
  CHECK(g.hot);
  CHECK(g.last_c == kHotC);
}

static void test_power_log() {
  PowerLog log{};
  CHECK_EQ(sizeof(PowerLog), (size_t) 8);  // the flash blob from the earlier guard
  CHECK(!power_log_start(log, false));
  CHECK_EQ(log.brownouts, 0u);
  CHECK(power_log_start(log, true));
  CHECK(power_log_start(log, true));
  CHECK_EQ(log.brownouts, 2u);
  CHECK(!power_log_start(log, false));
  CHECK_EQ(log.brownouts, 2u);
}

static void test_power_dip() {
  // A normal start: never dims, whatever the clock says.
  PowerDip none;
  CHECK(!none.light(0));
  CHECK(!none.light(1000));
  CHECK(!none.tick(5000));
  // A brownout start: the window opens when the display first lights, not
  // at boot, and holds for kDipMs.
  PowerDip d;
  d.pending = true;
  CHECK(!d.tick(400));  // nothing lit yet
  CHECK(d.light(500));
  CHECK(!d.pending);
  CHECK(d.light(500 + kDipMs - 1));
  CHECK(!d.tick(500 + kDipMs - 1));
  CHECK(d.tick(500 + kDipMs));  // once, when it closes
  CHECK(!d.tick(500 + kDipMs));
  CHECK(!d.light(500 + kDipMs));
  CHECK(!d.light(10 * kDipMs));
  // A brightness change inside the window stays dimmed; the window closes
  // on the next light() too, when the loop hasn't ticked yet.
  PowerDip e;
  e.pending = true;
  CHECK(e.light(100));
  CHECK(e.light(1100));
  CHECK(!e.light(100 + kDipMs));
  CHECK(!e.tick(100 + kDipMs + 1));
  // millis() wrapping doesn't stall it.
  PowerDip w;
  w.pending = true;
  const uint32_t m = 0xFFFFFFFFu - 1000;
  CHECK(w.light(m));
  CHECK(w.light(m + 2000));
  CHECK(w.tick(m + kDipMs));
}

static void test_guarded_brightness() {
  CHECK_EQ((int) dipped_brightness(128, false), 128);
  CHECK_EQ((int) dipped_brightness(255, false), 255);
  CHECK_EQ((int) dipped_brightness(128, true), 64);
  CHECK_EQ((int) dipped_brightness(255, true), 127);
  CHECK_EQ((int) dipped_brightness(1, true), 1);  // never off
  CHECK_EQ((int) dipped_brightness(0, true), 0);
  CHECK(guard_mark(false, false) == GuardMark::NONE);
  CHECK(guard_mark(true, false) == GuardMark::HEAT);
  CHECK(guard_mark(false, true) == GuardMark::POWER);
  CHECK(guard_mark(true, true) == GuardMark::POWER);

  char buf[96];
  guard_json_keys(buf, sizeof(buf), 47.25f, true, 4, true);
  CHECK_EQ(std::string(buf), std::string(",\"temp\":47.2,\"heat\":1,\"brownouts\":4,\"power\":\"dipped\""));
  guard_json_keys(buf, sizeof(buf), NAN, false, 4, false);
  CHECK_EQ(std::string(buf), std::string(",\"heat\":0,\"brownouts\":4,\"power\":\"ok\""));
  guard_json_keys(buf, sizeof(buf), 80.0f, true, 0, false);
  CHECK_EQ(std::string(buf), std::string(",\"temp\":80.0,\"heat\":1,\"brownouts\":0,\"power\":\"ok\""));
}

// Golf (golf.h): the tours' leaderboards, recorded live on 2026-11-06 and
// as a final on 2026-11-01 (fixtures/README.md). Steven Fisk (4426182) is
// the followed golfer: 97th in the live PGA document, 3rd in the final.
static std::string golf_head(const GolfBoard &b) {
  char out[kGolfHead];
  golf_header(b, out);
  return out;
}
// A parsed row as one line of text, in fixed columns, for checking what the
// read found: the place ("T10", "CUT"), the name, the total, and while a
// round is played today's score and the hole the golfer is through. 13
// columns for a single panel, " 1 Greyse -16", 25 for a wide one,
// " T1 M. Penge   -16  -5  F". The panel showed rows this way until the
// card became the top three (golf_card); the tests keep it as the read's
// summary.
constexpr int kGolfNarrow = 13;
constexpr int kGolfWide = 25;
static std::string golf_line(const GolfBoard &b, const GolfRow &r, bool wide) {
  char out[kGolfWide + 1], place[8], thru[4] = "", tail[9] = "";
  if (r.gone != GolfGone::NO)
    snprintf(place, sizeof(place), "%s", r.gone == GolfGone::CUT ? "CUT" : "OUT");
  else if (r.place == 0)
    snprintf(place, sizeof(place), "-");
  else
    snprintf(place, sizeof(place), "%s%u", wide && r.tied ? "T" : "", (unsigned) r.place);
  bool today = false, holes = false;
  if (wide && b.state == GolfState::IN && !b.playoff) {
    for (const GolfRow &g : b.rows) {
      today = today || g.today[0] != '\0';
      holes = holes || g.thru != 0;
    }
  }
  if (r.thru == 18)
    snprintf(thru, sizeof(thru), "F");
  else if (r.thru != 0)
    snprintf(thru, sizeof(thru), "%u", (unsigned) r.thru);
  if (holes)
    snprintf(tail, sizeof(tail), " %3.3s %2s", r.today, thru);
  else if (today)
    snprintf(tail, sizeof(tail), " %3.3s", r.today);
  const int pw = wide ? 3 : 2;
  const int len = (int) strlen(place);
  const int nw = (wide ? kGolfWide : kGolfNarrow) - (len > pw ? len : pw) - 5 - (int) strlen(tail);
  const char *name = r.name[0] != '\0' && (r.last[0] == '\0' || (wide && (int) strlen(r.name) <= nw)) ? r.name : r.last;
  snprintf(out, sizeof(out), "%*s %-*.*s %3.3s%s", pw, place, nw, nw, name, r.score[0] != '\0' ? r.score : "-", tail);
  return out;
}
// The card between games at one step: each line's place, name and total,
// "|" between the lines, and each line's colours where the check asks.
static std::string golf_card_line(const GolfBoard &b, uint32_t step, bool wide, const uint32_t *follow = nullptr,
                                  size_t nfollow = 0) {
  GolfCardText t;
  golf_card(b, step, wide, follow, nfollow, t);
  std::string out;
  for (uint8_t i = 0; i < t.n; i++)
    out += std::string(i ? "|" : "") + t.line[i].place + " " + t.line[i].name + " " + t.line[i].score;
  return out;
}

static void test_golf() {
  CHECK_EQ(golf_url(League::PGA), std::string("https://site.api.espn.com/apis/site/v2/sports/golf/pga/scoreboard"));
  CHECK_EQ(golf_url(League::LPGA), std::string("https://site.api.espn.com/apis/site/v2/sports/golf/lpga/scoreboard"));
  CHECK_EQ(golf_url(League::EUR), std::string("https://site.api.espn.com/apis/site/v2/sports/golf/eur/scoreboard"));
  CHECK_EQ((int) golf_slot(League::PGA), 0);
  CHECK_EQ((int) golf_slot(League::LPGA), 1);
  CHECK_EQ((int) golf_slot(League::EUR), 2);
  CHECK_EQ((int) golf_slot(League::NFL), -1);
  CHECK(golf_league(League::LPGA) && !golf_league(League::NBA));

  // The scores ESPN writes: under par, level, over, and none yet.
  int s = 99;
  CHECK(golf_score("-11", s) && s == -11);
  CHECK(golf_score("E", s) && s == 0);
  CHECK(golf_score("+4", s) && s == 4);
  CHECK(!golf_score("-", s));
  CHECK(!golf_score("", s));
  CHECK(!golf_score(nullptr, s));

  // The PGA Tour, round 2 in progress: Ben James leads at -11, four under
  // for the round and through 9 (he started on the back nine).
  std::string pga = slurp("fixtures/scoreboard_pga_20261106.json");
  GolfBoard b;
  CHECK(parse_golf(pga, League::PGA, nullptr, 0, b));
  CHECK(b.valid && b.state == GolfState::IN);
  CHECK_EQ(std::string(b.event), std::string("World Wide Technology Championship"));
  CHECK_EQ(b.event_id, 401850979u);
  CHECK_EQ(b.course_event, 0u);  // the scoreboard names no course
  CHECK_EQ((int) b.round, 2);
  CHECK_EQ((int) b.field, 120);
  CHECK_EQ(b.rows.size(), (size_t) kGolfTopRows);
  CHECK_EQ(b.rows[0].id, 5077389u);
  CHECK_EQ((int) b.rows[0].pos, 1);
  CHECK_EQ(std::string(b.rows[0].name), std::string("B. James"));
  CHECK_EQ(std::string(b.rows[0].last), std::string("James"));
  CHECK_EQ(std::string(b.rows[0].score), std::string("-11"));
  CHECK_EQ(std::string(b.rows[0].today), std::string("-4"));
  CHECK_EQ((int) b.rows[0].thru, 9);
  CHECK(!b.rows[0].favorite);
  CHECK_EQ(golf_head(b), std::string("PGA R2"));
  CHECK_EQ(golf_line(b, b.rows[0], false), std::string(" 1 James  -11"));
  CHECK_EQ(golf_line(b, b.rows[0], true), std::string("  1 B. James   -11  -4  9"));
  // The card between games: the top three, James alone at -11 and
  // Yellamaraju and Eckroat tied at -9 (the document's order 1 to 3). With
  // nobody followed it is one step of six seconds.
  CHECK_EQ(golf_card_line(b, 0, true), std::string("1 JAMES -11|T2 YELLAMA -9|T2 ECKROAT -9"));
  CHECK_EQ(golf_card_line(b, 0, false), std::string("1 JAMES -11|2 YELLA -9|2 ECKRO -9"));
  CHECK_EQ(golf_card_steps(b), 1u);
  CHECK_EQ(golf_card_step_ms(b), 6000u);
  CHECK_EQ(golf_card_line(b, 3, true), golf_card_line(b, 0, true));
  {
    GolfCardText t;
    golf_card(b, 0, true, nullptr, 0, t);
    CHECK_EQ((int) t.n, 3);
    CHECK_EQ((int) t.name_x, 28);
    CHECK_EQ(t.line[0].place_rgb, kGolfGold);  // the leader's place
    CHECK_EQ(t.line[1].place_rgb, kGolfDim);
    CHECK_EQ(t.line[0].score_rgb, kGolfRed);  // under par
    CHECK_EQ(t.line[0].name_rgb, kGolfWhite);
  }

  // A followed golfer past the top is pinned in, in position order, and
  // one inside the top is only marked.
  const uint32_t favs[] = {4426182, 5077389};
  GolfBoard fb;
  CHECK(parse_golf(pga, League::PGA, favs, 2, fb));
  CHECK_EQ(fb.rows.size(), (size_t) kGolfTopRows + 1);
  CHECK(fb.rows[0].favorite);
  const GolfRow &fisk = fb.rows.back();
  CHECK_EQ(fisk.id, 4426182u);
  CHECK_EQ((int) fisk.pos, 97);
  CHECK(fisk.favorite);
  CHECK_EQ(std::string(fisk.score), std::string("E"));
  CHECK_EQ(std::string(fisk.today), std::string("-1"));
  // On the card Fisk, 97th on E with two others (96 golfers under par in
  // the document), takes the third row on every other step of 1.5 s, four
  // steps a turn; James, followed too, is in the top three in his colour.
  CHECK_EQ(golf_card_extras(fb), 1u);
  CHECK_EQ(golf_card_steps(fb), 4u);
  CHECK_EQ(golf_card_step_ms(fb), 1500u);
  CHECK_EQ(golf_card_line(fb, 0, true, favs, 2), std::string("1 JAMES -11|T2 YELLAMA -9|T2 ECKROAT -9"));
  CHECK_EQ(golf_card_line(fb, 1, true, favs, 2), std::string("1 JAMES -11|T2 YELLAMA -9|T97 FISK E"));
  CHECK_EQ(golf_card_line(fb, 1, false, favs, 2), std::string("1 JAMES -11|2 YELLA -9|97 FISK E"));
  CHECK_EQ(golf_card_line(fb, 2, true, favs, 2), golf_card_line(fb, 0, true, favs, 2));
  CHECK_EQ(golf_card_line(fb, 3, true, favs, 2), golf_card_line(fb, 1, true, favs, 2));
  {
    GolfCardText t;
    golf_card(fb, 1, true, favs, 2, t);
    CHECK_EQ(t.line[0].name_rgb, kGolferColours[1]);  // James, the second followed
    CHECK_EQ(t.line[2].name_rgb, kGolferColours[0]);  // Fisk, the first
    CHECK_EQ(t.line[2].score_rgb, kGolfWhite);        // level par
    CHECK_EQ(t.line[2].place_rgb, kGolfDim);
  }

  // The firmware's path, a stream through espn_parse.cpp, reads the same,
  // and with the field kept for the moments it holds every golfer.
  {
    struct Src : ByteSource {
      const std::string &s;
      size_t at{0};
      explicit Src(const std::string &str) : s(str) {}
      size_t next_block(char *dst, size_t n) override {
        size_t k = std::min(n, s.size() - at);
        memcpy(dst, s.data() + at, k);
        at += k;
        return k;
      }
    } src(pga);
    GolfBoard sb;
    CHECK(parse_golf_from(src, League::PGA, favs, 2, sb, true));
    CHECK_EQ(sb.rows.size(), fb.rows.size());
    CHECK_EQ(sb.rows.back().id, 4426182u);
    CHECK_EQ(std::string(sb.rows[0].score), std::string(fb.rows[0].score));
    CHECK(sb.all.size() > fb.rows.size());
    CHECK(fb.all.empty());
  }

  // The LPGA in Japan: Nasa Hataoka leads at -12. The document has no
  // hole-by-hole linescores, so no thru: the rows say what ESPN said.
  std::string lpga = slurp("fixtures/scoreboard_lpga_20261106.json");
  GolfBoard lb;
  CHECK(parse_golf(lpga, League::LPGA, nullptr, 0, lb));
  CHECK(lb.state == GolfState::IN);
  CHECK_EQ(std::string(lb.event), std::string("TOTO Japan Classic"));
  CHECK_EQ(lb.event_id, 401835175u);
  CHECK_EQ((int) lb.field, 78);
  CHECK_EQ(lb.rows[0].id, 10484u);
  CHECK_EQ(std::string(lb.rows[0].score), std::string("-12"));
  CHECK_EQ(std::string(lb.rows[0].today), std::string("-8"));
  CHECK_EQ((int) lb.rows[0].thru, 0);
  CHECK_EQ(golf_head(lb), std::string("LPGA R2"));

  // The DP World Tour in Abu Dhabi: Tyrrell Hatton leads at -12.
  std::string eur = slurp("fixtures/scoreboard_eur_20261106.json");
  GolfBoard eb;
  CHECK(parse_golf(eur, League::EUR, nullptr, 0, eb));
  CHECK_EQ(std::string(eb.event), std::string("Abu Dhabi Aldar Championship"));
  CHECK_EQ(eb.event_id, 401822708u);
  CHECK_EQ(eb.rows[0].id, 5553u);
  CHECK_EQ(std::string(eb.rows[0].today), std::string("-7"));
  CHECK_EQ(golf_head(eb), std::string("DPWT R2"));

  // A final, from the week before: Andrew Novak won at -25. Billy Horschel
  // (1651) is last at E with no score in any round (he withdrew before the
  // first): pinned in as a favorite, he has no round score for round 4.
  std::string fin = slurp("fixtures/scoreboard_pga_final_20261101.json");
  const uint32_t hfavs[] = {1651};
  GolfBoard gb;
  CHECK(parse_golf(fin, League::PGA, hfavs, 1, gb));
  CHECK(gb.state == GolfState::POST);
  CHECK_EQ((int) gb.round, 4);
  CHECK_EQ(std::string(gb.detail), std::string("Complete"));
  CHECK_EQ(gb.rows[0].id, 11332u);
  CHECK_EQ(std::string(gb.rows[0].score), std::string("-25"));
  CHECK_EQ(golf_head(gb), std::string("PGA FINAL"));
  const GolfRow &billy = gb.rows.back();
  CHECK_EQ(billy.id, 1651u);
  CHECK_EQ((int) billy.pos, 120);
  CHECK_EQ(std::string(billy.score), std::string("E"));
  CHECK_EQ(std::string(billy.today), std::string(""));
  CHECK(billy.gone == GolfGone::LEFT);
  CHECK_EQ(golf_line(gb, billy, false), std::string("OUT Horsc   E"));
  CHECK_EQ(golf_line(gb, billy, true), std::string("OUT B. Horschel         E"));
  CHECK_EQ((int) billy.thru, 0);
  // Fresh through the week after the final, not a month later, not with
  // no clock.
  CHECK(golf_fresh(gb, gb.end_epoch + 3600));
  CHECK(golf_fresh(gb, gb.end_epoch + kGolfStaleSecs));
  CHECK(!golf_fresh(gb, gb.end_epoch + kGolfStaleSecs + 1));
  CHECK(!golf_fresh(gb, 0));
  // A round being played is read again in minutes, a finished event every
  // few hours.
  CHECK(b.round_live);
  auto read_ms = [](GolfBoard board, int64_t at) {
    board.read_epoch = at;
    return golf_read_ms(board);
  };
  CHECK_EQ(read_ms(b, b.start_epoch + 86400), kGolfLiveReadMs);
  CHECK(!gb.round_live);
  CHECK_EQ(read_ms(gb, gb.end_epoch + 3600), kGolfIdleReadMs);
  // Scores of a tournament in progress are left off once their read is an
  // hour old; a final's stay.
  b.read_epoch = b.start_epoch + 86400;
  CHECK(golf_fresh(b, b.read_epoch + kGolfOldSecs));
  CHECK(!golf_fresh(b, b.read_epoch + kGolfOldSecs + 1));

  // Weather stopped round 3 of The RSM Classic: ESPN keeps the event "in"
  // but the round's own state is "post". The board still reads R3, not a
  // final, and is read every half hour until play starts again. The whole
  // 592 KB document parses through the filter.
  std::string sus = slurp("fixtures/scoreboard_pga_20261121_suspended.json");
  GolfBoard sb;
  CHECK(parse_golf(sus, League::PGA, nullptr, 0, sb));
  CHECK(sb.state == GolfState::IN);
  CHECK(!sb.round_live);
  CHECK_EQ(std::string(sb.detail), std::string("Round 3 - Suspended"));
  CHECK_EQ(golf_head(sb), std::string("PGA R3"));
  CHECK_EQ((int) sb.field, 147);
  CHECK_EQ(std::string(sb.rows[0].name), std::string("M. Penge"));
  CHECK_EQ(std::string(sb.rows[0].score), std::string("-9"));
  CHECK(!sb.round_done);
  CHECK_EQ(read_ms(sb, sb.start_epoch + 2 * 86400), kGolfBreakReadMs);
  CHECK_EQ(read_ms(sb, sb.end_epoch + 3600), kGolfBreakReadMs);

  // Before an event: every few hours, then every half hour from 12 hours
  // before its date until it starts, or until it is four days late.
  GolfBoard pre;
  pre.valid = true;
  pre.state = GolfState::PRE;
  pre.start_epoch = 1800000000;
  const int64_t lead = pre.start_epoch - kGolfLeadSecs;
  CHECK_EQ(read_ms(pre, lead - 2 * 86400), kGolfIdleReadMs);
  CHECK_EQ(read_ms(pre, lead - 3600), 3600u * 1000u);
  CHECK_EQ(read_ms(pre, lead - 60), kGolfBreakReadMs);
  CHECK_EQ(read_ms(pre, lead + 60), kGolfBreakReadMs);
  CHECK_EQ(read_ms(pre, pre.start_epoch + 6 * 3600), kGolfBreakReadMs);
  CHECK_EQ(read_ms(pre, pre.start_epoch + kGolfStaleSecs + 1), kGolfIdleReadMs);
  CHECK_EQ(read_ms(pre, 0), kGolfIdleReadMs);

  // A team event lists pairs, not golfers: the board shows them by the
  // pair's name on both panels.
  std::string team = slurp("fixtures/scoreboard_pga_team_20260426.json");
  GolfBoard tb;
  CHECK(parse_golf(team, League::PGA, nullptr, 0, tb));
  CHECK(tb.state == GolfState::POST);
  CHECK_EQ(std::string(tb.event), std::string("Zurich Classic of New Orleans"));
  CHECK_EQ(std::string(tb.rows[0].name), std::string("Smalley/Springer"));
  CHECK_EQ(std::string(tb.rows[0].score), std::string("-30"));
  CHECK_EQ(golf_line(tb, tb.rows[0], false), std::string(" 1 Smalle -30"));
  CHECK_EQ(golf_line(tb, tb.rows[0], true), std::string("  1 Smalley/Springer  -30"));

  // Not golf: a team game's document and an empty one both refuse.
  GolfBoard no;
  std::string nfl = slurp("fixtures/event_nfl_pre.json");
  CHECK(!parse_golf(nfl, League::PGA, nullptr, 0, no));
  std::string empty = "{}";
  CHECK(!parse_golf(empty, League::PGA, nullptr, 0, no));

  // A golfer favorite is a known favorite (set_request.h). Golf leagues
  // never enter the Live games lists (a leaderboard is not a game), and
  // the tours take turns in slot order.
  CHECK(known_team((uint8_t) League::PGA, 5077389));
  CHECK(known_team((uint8_t) League::LPGA, 10484));
  CHECK(!known_team((uint8_t) League::PGA, 0));
  std::vector<League> live = live_leagues(0, {(uint8_t) League::PGA, (uint8_t) League::NFL});
  CHECK_EQ(live.size(), (size_t) 1);
  CHECK(live[0] == League::NFL);
  std::vector<League> scan = scan_leagues((uint8_t) Mode::LIVE, {League::NFL, League::PGA});
  CHECK_EQ(scan.size(), (size_t) 1);
  CHECK(scan[0] == League::NFL);
  CHECK_EQ(golf_next(0b101, 0), 2);
  CHECK_EQ(golf_next(0b101, 2), 0);
  CHECK_EQ(golf_next(0, -1), -1);
  const uint32_t two[] = {9478, 46046}, swapped[] = {46046, 9478}, other[] = {9478, 11098};
  CHECK(golf_same_favs(two, 2, swapped, 2));
  CHECK(golf_same_favs(nullptr, 0, nullptr, 0));
  CHECK(!golf_same_favs(two, 2, two, 1));
  CHECK(!golf_same_favs(two, 1, two, 2));
  CHECK(!golf_same_favs(two, 2, other, 2));
}

// The end of The RSM Classic (2026-11-23, a four-way playoff) and the days
// after it, with a missed cut, a withdrawal, and the other weeks that have no
// leaderboard to show.
static void test_golf_weeks() {
  const uint32_t sami[] = {4585548, 9569, 11098};  // Valimaki, Duncan (cut), Champ (withdrew)
  auto read = [&](const char *name, GolfBoard &b, League l = League::PGA) {
    std::string json = slurp((std::string("fixtures/scoreboard_") + name).c_str());
    b = GolfBoard();
    return parse_golf(json, l, sami, 3, b);
  };
  auto read_ms = [](GolfBoard board, int64_t at) {
    board.read_epoch = at;
    return golf_read_ms(board);
  };

  // Round 4 is over with four golfers on -16: they share first. The day is
  // the event's last, so the board stays at the live pace for the playoff.
  GolfBoard b;
  CHECK(read("pga_20261123_r4_done.json", b));
  CHECK(b.state == GolfState::IN && !b.round_live && b.round_done && !b.playoff);
  CHECK_EQ(golf_head(b), std::string("PGA R4"));
  CHECK_EQ(golf_line(b, b.rows[0], false), std::string(" 1 Li     -16"));
  CHECK_EQ(golf_line(b, b.rows[3], false), std::string(" 1 Thorbj -16"));
  CHECK_EQ(golf_line(b, b.rows[0], true), std::string(" T1 H. Li      -16  -5  F"));
  CHECK_EQ(golf_line(b, b.rows[3], true), std::string(" T1 Thorbjorns -16  -3  F"));
  CHECK_EQ(golf_line(b, b.rows[4], true), std::string(" T5 J. Koivun  -14  -4  F"));
  CHECK_EQ(golf_line(b, b.rows[7], true), std::string(" T7 Dumont de  -13  -3  F"));
  CHECK_EQ(golf_line(b, b.rows[8], true), std::string("  9 N. Dunlap  -12  -6  F"));
  const int64_t done_at = parse_iso8601_z("2026-11-23T19:10Z");
  CHECK_EQ(read_ms(b, done_at), kGolfLiveReadMs);
  CHECK_EQ(read_ms(b, done_at - 86400), kGolfBreakReadMs);
  CHECK_EQ(read_ms(b, b.end_epoch + 86400), kGolfBreakReadMs);
  // A followed golfer outside the ten, one who missed the cut and one who
  // withdrew.
  CHECK_EQ(b.rows.size(), (size_t) 13);
  CHECK_EQ(golf_line(b, b.rows[10], true), std::string("T10 Valimaki   -11  -2  F"));
  CHECK_EQ((int) b.rows[10].place, 10);
  CHECK(b.rows[10].tied && b.rows[10].gone == GolfGone::NO);
  CHECK_EQ(golf_line(b, b.rows[11], false), std::string("CUT Dunca  -1"));
  CHECK_EQ(golf_line(b, b.rows[12], false), std::string("OUT Champ  +5"));

  // The playoff, which ESPN calls period 5: named, its golfers still tied,
  // and nobody who isn't in it marked out.
  GolfBoard p;
  CHECK(read("pga_20261123_playoff.json", p));
  CHECK(p.playoff && p.round_live);
  CHECK_EQ((int) p.round, 5);
  CHECK_EQ(golf_head(p), std::string("PGA PLAYOFF"));
  CHECK_EQ(golf_line(p, p.rows[0], true), std::string(" T1 H. Li             -16"));
  CHECK_EQ(golf_line(p, p.rows[4], true), std::string(" T5 J. Koivun         -14"));
  CHECK(p.rows[10].gone == GolfGone::NO && p.rows[11].gone == GolfGone::CUT && p.rows[12].gone == GolfGone::LEFT);
  CHECK_EQ(read_ms(p, done_at), kGolfLiveReadMs);

  // The final: the winner alone in first, the other three share second.
  GolfBoard f;
  CHECK(read("pga_20261123_final.json", f));
  CHECK(f.state == GolfState::POST && !f.playoff);
  CHECK_EQ(golf_head(f), std::string("PGA FINAL"));
  CHECK_EQ(golf_line(f, f.rows[0], true), std::string("  1 M. Penge          -16"));
  CHECK_EQ(golf_line(f, f.rows[1], true), std::string(" T2 H. Li             -16"));
  CHECK_EQ(golf_line(f, f.rows[3], true), std::string(" T2 M. Thorbjornsen   -16"));
  CHECK_EQ(golf_line(f, f.rows[4], true), std::string(" T5 J. Koivun         -14"));
  CHECK(f.rows[10].gone == GolfGone::NO && f.rows[11].gone == GolfGone::CUT && f.rows[12].gone == GolfGone::LEFT);

  // The morning after, ESPN lists the next event with no field. The read is
  // a good one: the final stays up until it is stale, and the next event's
  // date sets the pace.
  GolfBoard next;
  CHECK(read("pga_20261124_next.json", next));
  CHECK(next.valid && next.state == GolfState::PRE && next.rows.empty());
  CHECK_EQ(std::string(next.event), std::string("Hero World Challenge"));
  const int64_t tue = parse_iso8601_z("2026-11-24T16:00Z");
  CHECK(!golf_fresh(next, tue));
  GolfBoard kept;
  golf_take(kept, std::move(f), tue - 86400);
  const uint32_t final_event = kept.event_id;
  golf_take(kept, GolfBoard(next), tue);
  CHECK_EQ(golf_head(kept), std::string("PGA FINAL"));
  CHECK_EQ(kept.course_event, 0u);  // no course read for the next event: nothing carried
  // The next event's course, read with it (Albany GC, from its recorded
  // leaderboard), rides on the kept final, so the next read carries it over
  // instead of reading the leaderboard again.
  GolfBoard next_course(next);
  next_course.course_event = next.event_id;
  next_course.course_id = 10697;
  next_course.courses = 1;
  next_course.cut.round = 2;  // and its cut round, so the cut is read again after it
  golf_take(kept, std::move(next_course), tue);
  CHECK_EQ(golf_head(kept), std::string("PGA FINAL"));
  CHECK_EQ(kept.event_id, final_event);
  CHECK(next.event_id != 0 && kept.course_event == next.event_id);
  CHECK_EQ(kept.course_id, 10697u);
  CHECK_EQ((int) kept.courses, 1);
  CHECK_EQ((int) kept.cut.round, 2);
  CHECK(golf_fresh(kept, tue));
  CHECK_EQ(kept.next_epoch, next.start_epoch);
  CHECK_EQ(golf_read_ms(kept), kGolfIdleReadMs);
  CHECK(!golf_fresh(kept, kept.end_epoch + kGolfStaleSecs + 1));
  golf_take(kept, GolfBoard(next), next.start_epoch - 3600);
  CHECK_EQ(golf_read_ms(kept), kGolfBreakReadMs);
  // With no final to keep (a restart that week, or the panel missed the
  // end), the card has nothing, and the pace is the same.
  GolfBoard fresh_boot;
  golf_take(fresh_boot, GolfBoard(next), tue);
  CHECK(!golf_fresh(fresh_boot, tue));
  CHECK_EQ(golf_read_ms(fresh_boot), kGolfIdleReadMs);
  golf_take(b, GolfBoard(next), tue);
  CHECK(!golf_fresh(b, tue) && b.rows.empty());

  // A field posted before the event, everyone at level par in no order, is
  // no leaderboard either.
  GolfBoard field;
  CHECK(read("eur_20261125_pre.json", field, League::EUR));
  CHECK_EQ((int) field.field, 156);
  CHECK(!golf_fresh(field, parse_iso8601_z("2026-11-25T15:00Z")));
  golf_take(kept, std::move(field), tue);
  CHECK_EQ(golf_head(kept), std::string("PGA FINAL"));
  // Nor is an event in progress before anyone has a score.
  std::string json = R"({"events":[{"name":"Dawn Open","date":"2026-12-03T05:00Z","status":{"type":{"state":"in"}},
    "competitions":[{"competitors":[{"id":"1","order":1,"athlete":{"shortName":"A. A"},"score":"-"}],
    "status":{"period":1,"type":{"state":"in"}}}]}]})";
  GolfBoard dawn;
  CHECK(parse_golf(json, League::PGA, nullptr, 0, dawn));
  CHECK(!golf_scored(dawn));
  golf_take(kept, std::move(dawn), next.start_epoch + 8 * 3600);
  CHECK_EQ(golf_head(kept), std::string("PGA FINAL"));
  CHECK_EQ(golf_read_ms(kept), kGolfBreakReadMs);
  // A board with scores takes over from the final.
  GolfBoard live;
  CHECK(read("pga_20261123_playoff.json", live));
  golf_take(kept, std::move(live), next.start_epoch + 9 * 3600);
  CHECK_EQ(golf_head(kept), std::string("PGA PLAYOFF"));

  // No events at all (the off-season) is a good read of an empty week. A
  // reply with no list of events is not.
  json = R"({"leagues":[],"events":[]})";
  GolfBoard none;
  CHECK(parse_golf(json, League::PGA, nullptr, 0, none));
  CHECK(none.valid && !golf_fresh(none, tue));
  CHECK_EQ(read_ms(none, tue), kGolfIdleReadMs);
  // The same empty answer in the middle of a round, ESPN having a bad
  // moment: the board in play stays, scores as old as the last good read,
  // and the next read comes at the round's pace, not six hours on.
  {
    GolfBoard on;
    CHECK(read("pga_20261123_playoff.json", on));
    const int64_t at = parse_iso8601_z("2026-11-23T19:40Z");
    GolfBoard kept_on;
    golf_take(kept_on, std::move(on), at);
    const size_t rows = kept_on.rows.size();
    GolfBoard blank;
    std::string empty_week = R"({"leagues":[],"events":[]})";
    CHECK(parse_golf(empty_week, League::PGA, nullptr, 0, blank));
    golf_take(kept_on, std::move(blank), at + 300);
    CHECK(kept_on.state == GolfState::IN);
    CHECK_EQ(golf_head(kept_on), std::string("PGA PLAYOFF"));
    CHECK_EQ(kept_on.rows.size(), rows);
    CHECK_EQ(kept_on.read_epoch, at);  // what was read last
    CHECK(golf_fresh(kept_on, at + 300));
    CHECK(!golf_fresh(kept_on, at + kGolfOldSecs + 1));  // its scores still age
    CHECK(golf_read_ms(kept_on) <= kGolfBreakReadMs);
    // The next good read takes over.
    GolfBoard after;
    CHECK(read("pga_20261123_final.json", after));
    golf_take(kept_on, std::move(after), at + 600);
    CHECK_EQ(golf_head(kept_on), std::string("PGA FINAL"));
    // Days past the event's end, an empty answer is the week being over.
    GolfBoard old_on;
    CHECK(read("pga_20261123_playoff.json", old_on));
    const int64_t late = old_on.end_epoch + kGolfStaleSecs + 1;
    GolfBoard old_kept;
    golf_take(old_kept, std::move(old_on), late - 600);
    GolfBoard old_blank;
    CHECK(parse_golf(empty_week, League::PGA, nullptr, 0, old_blank));
    golf_take(old_kept, std::move(old_blank), late);
    CHECK(old_kept.rows.empty() && old_kept.state != GolfState::IN);
  }
  json = R"({"code":404,"message":"not found"})";
  CHECK(!parse_golf(json, League::PGA, nullptr, 0, none));
  json = R"({"events":null})";
  CHECK(!parse_golf(json, League::PGA, nullptr, 0, none));

  // The Presidents Cup's two sides are not a leaderboard.
  GolfBoard cup;
  CHECK(read("pga_20260924_presidents_cup.json", cup));
  CHECK_EQ((int) cup.field, 2);
  CHECK(cup.rows.empty() && !golf_fresh(cup, cup.end_epoch));

  // Brooks Koepka withdrew in round 4 of the 2026 Canadian Open, listed
  // last at -6. In the LPGA's document a golfer who missed the cut has no
  // line for round 3 and an empty one for round 4.
  const uint32_t koepka[] = {6798, 3474};
  json = slurp("fixtures/scoreboard_pga_20260614_final.json");
  GolfBoard can;
  CHECK(parse_golf(json, League::PGA, koepka, 2, can));
  CHECK_EQ(can.rows.size(), (size_t) 12);
  CHECK_EQ(golf_line(can, can.rows[10], false), std::string("OUT Koepk  -6"));
  CHECK_EQ(golf_line(can, can.rows[11], false), std::string("OUT Warin   E"));
  CHECK(!can.rows[0].tied && can.rows[0].place == 1);
  const uint32_t cut[] = {4832026, 8807};
  json = slurp("fixtures/scoreboard_lpga_20260830_final.json");
  GolfBoard fm;
  CHECK(parse_golf(json, League::LPGA, cut, 2, fm));
  CHECK_EQ(golf_line(fm, fm.rows[10], false), std::string("CUT Wanna  +1"));
  CHECK_EQ(golf_line(fm, fm.rows[11], false), std::string("OUT Yang    E"));

  // The DP World Tour gives a golfer who missed the cut empty lines for
  // rounds 3 and 4; one who withdrew in round 4 has that one empty. Thriston
  // Lawrence won a playoff, which ESPN leaves as the final's round 5.
  const uint32_t omega[] = {5119683, 5100, 5312609};
  json = slurp("fixtures/scoreboard_eur_20260906_final.json");
  GolfBoard om;
  CHECK(parse_golf(json, League::EUR, omega, 3, om));
  CHECK_EQ((int) om.round, 5);
  CHECK_EQ(om.rows.size(), (size_t) 13);
  for (size_t i = 0; i < 10; i++)
    CHECK(om.rows[i].gone == GolfGone::NO);
  CHECK_EQ(golf_line(om, om.rows[0], false), std::string(" 1 Lawren -18"));
  CHECK_EQ(golf_line(om, om.rows[1], true), std::string("  2 P. Casey          -18"));
  CHECK_EQ(golf_line(om, om.rows[10], false), std::string("CUT Ding   -2"));
  CHECK_EQ(golf_line(om, om.rows[11], false), std::string("OUT de Ja  +2"));
  CHECK_EQ(golf_line(om, om.rows[12], false), std::string("OUT Kanek   E"));
  // A 54-hole LPGA final: the cut golfers have no round 3 line.
  const uint32_t shoprite[] = {7858, 4397117, 8543};
  json = slurp("fixtures/scoreboard_lpga_20260531_final.json");
  GolfBoard sr;
  CHECK(parse_golf(json, League::LPGA, shoprite, 3, sr));
  CHECK_EQ((int) sr.round, 3);
  CHECK(sr.rows[0].gone == GolfGone::NO && sr.rows[9].gone == GolfGone::NO);
  CHECK(sr.rows[10].gone == GolfGone::NO && sr.rows[11].gone == GolfGone::LEFT && sr.rows[12].gone == GolfGone::LEFT);
  // A 54-hole final after a playoff, which is round 4 there: whether ESPN
  // scores the playoff's line or leaves it empty, nobody is marked cut.
  for (const char *extra : {"-1", "-"}) {
    json = R"({"events":[{"name":"Fifty Four","status":{"type":{"state":"post"}},"competitions":[{"competitors":[)";
    for (int i = 1; i <= 40; i++) {
      json += std::string(i > 1 ? "," : "") + "{\"id\":\"" + std::to_string(i) + "\",\"order\":" + std::to_string(i) +
              ",\"score\":\"-" + std::to_string(i <= 2 ? 12 : 11 - i / 8) + "\",\"athlete\":{\"shortName\":\"P. P" +
              std::to_string(i) + "\"},\"linescores\":[";
      for (int k = 1; k <= (i <= 2 ? 4 : 3); k++)
        json += std::string(k > 1 ? "," : "") + "{\"period\":" + std::to_string(k) + ",\"displayValue\":\"" +
                (k == 4 ? extra : "-3") + "\"}";
      json += "]}";
    }
    json += R"(],"status":{"period":4,"type":{"state":"post","completed":true,"shortDetail":"Complete"}}}]}]})";
    GolfBoard ff;
    const uint32_t last[] = {40};
    CHECK(parse_golf(json, League::LPGA, last, 1, ff));
    CHECK_EQ((int) ff.round, 4);
    CHECK_EQ(ff.rows.size(), (size_t) 11);
    for (const GolfRow &r : ff.rows)
      CHECK(r.gone == GolfGone::NO);
    CHECK(ff.rows[0].place == 1 && !ff.rows[0].tied && ff.rows[1].place == 2 && !ff.rows[1].tied);
  }

  // A suffix is not a surname, and a place past 99 takes the name's room.
  json = R"({"events":[{"name":"Names","status":{"type":{"state":"in"}},"competitions":[{"competitors":[)";
  for (int i = 1; i <= 120; i++)
    json += std::string(i > 1 ? "," : "") + "{\"id\":\"" + std::to_string(i) + "\",\"order\":" + std::to_string(i) +
            ",\"score\":\"+" + std::to_string(i / 2) +
            "\",\"athlete\":{\"shortName\":\"H. Varner III\",\"displayName\":\"Harold Varner III\"}}";
  json += R"(],"status":{"period":1,"type":{"state":"in"}}}]}]})";
  const uint32_t far[] = {115};
  GolfBoard nb;
  CHECK(parse_golf(json, League::PGA, far, 1, nb));
  CHECK_EQ(std::string(nb.rows[0].last), std::string("Varner III"));
  CHECK_EQ(golf_line(nb, nb.rows[10], false), std::string("114 Varne +57"));
  CHECK_EQ(golf_line(nb, nb.rows[10], true), std::string("T114 H. Varner III    +57"));
}

// The panel reads a tour's document from a stream (parse_golf walks it and
// reads one golfer at a time), a few bytes per read() as the gzip reply
// inflates.
struct GolfStream {
  const std::string &s;
  size_t pos{0};
  int read() { return pos < s.size() ? (unsigned char) s[pos++] : -1; }
  size_t readBytes(char *dst, size_t n) {
    size_t take = std::min(std::min(n, (size_t) 7), s.size() - pos);
    memcpy(dst, s.data() + pos, take);
    pos += take;
    return take;
  }
};

// Everything a board shows, for comparing two reads.
static std::string golf_text(const GolfBoard &b) {
  std::string out = golf_head(b) + "|" + b.event + "|" + b.detail + "|" + std::to_string(b.field) + "|" +
                    std::to_string(b.start_epoch) + "|" + std::to_string(b.end_epoch) + (b.round_live ? "|live" : "");
  for (const GolfRow &r : b.rows)
    out += "\n" + std::to_string(r.id) + (r.favorite ? "*" : " ") + golf_line(b, r, true) + "|" + golf_line(b, r, false);
  return out;
}

static void test_golf_stream() {
  // Every fixture reads the same from a stream as from a string.
  const uint32_t favs[] = {4426182, 5077389, 1651};
  for (const char *name : {"fixtures/scoreboard_pga_20261106.json", "fixtures/scoreboard_lpga_20261106.json",
                           "fixtures/scoreboard_eur_20261106.json", "fixtures/scoreboard_pga_final_20261101.json",
                           "fixtures/scoreboard_pga_20261121_suspended.json", "fixtures/scoreboard_pga_team_20260426.json",
                           "fixtures/scoreboard_pga_20261123_r4_done.json", "fixtures/scoreboard_pga_20261123_playoff.json",
                           "fixtures/scoreboard_pga_20261123_final.json", "fixtures/scoreboard_pga_20261124_next.json",
                           "fixtures/scoreboard_pga_20260614_final.json", "fixtures/scoreboard_lpga_20260830_final.json",
                           "fixtures/scoreboard_eur_20261125_pre.json", "fixtures/scoreboard_eur_20260906_final.json",
                           "fixtures/scoreboard_lpga_20260531_final.json"}) {
    std::string json = slurp(name);
    GolfBoard a, b;
    GolfStream in{json};
    CHECK(parse_golf(json, League::PGA, favs, 3, a));
    CHECK(parse_golf(in, League::PGA, favs, 3, b));
    CHECK_EQ(golf_text(b), golf_text(a));
  }

  // A reply cut off part way through a golfer is a failed read, from a
  // string and from a stream, and so is one cut off after the field.
  std::string sus = slurp("fixtures/scoreboard_pga_20261121_suspended.json");
  GolfBoard no;
  const size_t mid = sus.find("\"order\":50");
  CHECK(mid != std::string::npos);
  std::string cut = sus.substr(0, mid + 200);
  CHECK(!parse_golf(cut, League::PGA, nullptr, 0, no));
  GolfStream cut_in{cut};
  CHECK(!parse_golf(cut_in, League::PGA, nullptr, 0, no));
  cut = sus.substr(0, sus.size() - 10);
  CHECK(!parse_golf(cut, League::PGA, nullptr, 0, no));
  CHECK(!no.valid);

  // An event in progress with no competitors list is passed over for the
  // next event with a field.
  std::string json = R"({"events":[
    {"name":"Live Open","status":{"type":{"state":"in"}},"competitions":[{"status":{"period":1}}]},
    {"name":"Done Classic","status":{"type":{"state":"post"}},"competitions":[{"competitors":[
      {"id":"1","order":1,"athlete":{"shortName":"A. Done","displayName":"Al Done"},"score":"-9"}],
      "status":{"period":4,"type":{"state":"post","detail":"Final"}}}]}]})";
  GolfBoard gb;
  CHECK(parse_golf(json, League::PGA, nullptr, 0, gb));
  CHECK_EQ(std::string(gb.event), std::string("Done Classic"));
  CHECK(gb.state == GolfState::POST);
  CHECK_EQ(std::string(gb.detail), std::string("Final"));
  // With no competitors anywhere the read is good and the board is empty.
  json = R"({"events":[{"name":"Live Open","status":{"type":{"state":"in"}},"competitions":[{"status":{"period":1}}]}]})";
  GolfBoard blank;
  CHECK(parse_golf(json, League::PGA, nullptr, 0, blank));
  CHECK(blank.valid && blank.rows.empty() && !golf_scored(blank));

  // Elements of the wrong type count in the field and are never rows; a
  // field of the wrong type reads as missing.
  json = R"({"events":[{"name":"Test Open","status":{"type":{"state":"in"}},"competitions":[{
    "competitors":[7, "x", [1,2], null, true,
      {"id":"11","order":1,"athlete":{"shortName":"A. One","displayName":"Al One"},"score":"-5",
       "linescores":[{"period":2,"displayValue":"-2","linescores":[{"period":1},{"period":2},3]}]},
      {"id":12,"order":2,"athlete":{"shortName":["B"],"displayName":{"x":1}},"team":{"displayName":"Two/Pair"},
       "score":-4,"linescores":{"period":2}},
      {"id":"13","order":"3","athlete":"C. Three","score":"+1"},
      {"id":"14","order":-4,"athlete":{"shortName":"D. Four"},"score":"E","linescores":[1,{"period":"2"}]}],
    "status":{"period":2,"type":{"state":"in","shortDetail":"Round 2"}}}]}]})";
  GolfBoard tb;
  GolfStream tin{json};
  CHECK(parse_golf(tin, League::PGA, nullptr, 0, tb));
  CHECK_EQ((int) tb.field, 9);
  CHECK_EQ(tb.rows.size(), (size_t) 2);
  CHECK(tb.round_live);
  CHECK_EQ(std::string(tb.rows[0].today), std::string("-2"));
  CHECK_EQ((int) tb.rows[0].thru, 3);
  CHECK_EQ(std::string(tb.rows[1].name), std::string("Two/Pair"));
  CHECK_EQ(tb.rows[1].id, 0u);
  CHECK_EQ(std::string(tb.rows[1].score), std::string(""));
  CHECK_EQ((int) tb.rows[1].thru, 0);

  // The second event is the one in progress: it wins over the final before
  // it, and the event after it is never read into a board.
  json = R"({"season":2026,"leagues":[{"calendar":[{"label":"}]"}]}],"events":[
    {"name":"Empty","status":{"type":{"state":"in"}},"competitions":[{"competitors":[]}]},
    {"name":"Done Classic","status":{"type":{"state":"post"}},"competitions":[{"competitors":[
      {"id":"1","order":1,"athlete":{"shortName":"A. Done","displayName":"Al Done"},"score":"-9"}]}]},
    {"name":"Live Open","status":{"type":{"state":"in"}},"competitions":[{"competitors":[
      {"id":"2","order":1,"athlete":{"shortName":"B. Live","displayName":"Bo Live"},"score":"-3",
       "linescores":[{"period":1,"displayValue":"-3","linescores":[{},{},{},{}]}]}],
      "status":{"period":1,"type":{"state":"in","shortDetail":"Round 1 - In Progress"}}}]},
    {"name":"Later Open","status":{"type":{"state":"in"}},"competitions":[{"competitors":[
      {"id":"3","order":1,"athlete":{"shortName":"C. Late"},"score":"E"}]}]}],"provider":{"id":1.5}})";
  GolfBoard lb;
  CHECK(parse_golf(json, League::PGA, nullptr, 0, lb));
  CHECK_EQ(std::string(lb.event), std::string("Live Open"));
  CHECK(lb.round_live);
  CHECK_EQ((int) lb.round, 1);
  CHECK_EQ(lb.rows[0].id, 2u);
  CHECK_EQ(std::string(lb.rows[0].today), std::string("-3"));
  CHECK_EQ((int) lb.rows[0].thru, 4);
  // Two events in progress in one week, as ESPN listed the Australian Open
  // and the Nedbank Golf Challenge on 12/4/2026: with no followed golfer the
  // first is the board, with one in the second that one is, and a followed
  // golfer in a final doesn't win over an event in progress.
  const uint32_t late_fav[] = {3};
  GolfBoard fb;
  CHECK(parse_golf(json, League::PGA, late_fav, 1, fb));
  CHECK_EQ(std::string(fb.event), std::string("Later Open"));
  CHECK(!fb.rows.empty() && fb.rows[0].favorite);
  const uint32_t done_fav[] = {1};
  CHECK(parse_golf(json, League::PGA, done_fav, 1, fb));
  CHECK_EQ(std::string(fb.event), std::string("Live Open"));
  const uint32_t live_fav[] = {2};
  CHECK(parse_golf(json, League::PGA, live_fav, 1, fb));
  CHECK_EQ(std::string(fb.event), std::string("Live Open"));
  GolfStream fav_in{json};
  CHECK(parse_golf(fav_in, League::PGA, late_fav, 1, fb));
  CHECK_EQ(std::string(fb.event), std::string("Later Open"));
  // A broken event after the one picked still fails the read.
  std::string broken = json;
  broken.replace(broken.find("\"C. Late\""), 9, "\"C. Late");
  CHECK(!parse_golf(broken, League::PGA, nullptr, 0, no));

  // So does a bad value in a later event, or in a competition after the first.
  for (const char *bad : {R"({"name":1.2.3})", R"({"name":"x\q"})",
                          R"({"competitions":[{},{"status":{"period":1-2}}]})",
                          R"({"competitions":[{},{"competitors":[{"order":1.2.3}]}]})"}) {
    broken = json.substr(0, json.rfind("],\"provider\"")) + "," + bad + "]}";
    CHECK(!parse_golf(broken, League::PGA, nullptr, 0, no));
  }

  // A document that repeats an order keeps the top at kGolfTopRows rows.
  json = R"({"events":[{"competitions":[{"competitors":[)";
  for (int i = 0; i < 40; i++)
    json += std::string(i ? "," : "") + "{\"id\":\"" + std::to_string(i + 1) + "\",\"order\":1,\"athlete\":{\"shortName\":\"G\"}}";
  json += "]}]}]}";
  const uint32_t many[] = {30, 31, 32, 33, 34, 35, 36, 37};
  GolfBoard rb;
  CHECK(parse_golf(json, League::PGA, many, 8, rb));
  CHECK_EQ((int) rb.field, 40);
  CHECK_EQ(rb.rows.size(), (size_t) kGolfRowsMax);
  CHECK_EQ(rb.rows.back().id, 35u);

  // A followed golfer with no name gets no row and leaves the favorites'
  // room to the named ones.
  json = R"({"events":[{"competitions":[{"competitors":[)";
  for (int i = 1; i <= 17; i++)
    json += std::string(i > 1 ? "," : "") + "{\"id\":\"" + std::to_string(i == 11 ? 100 : i > 11 ? 89 + i : i) +
            "\",\"order\":" + std::to_string(i) + (i == 11 ? "}" : ",\"athlete\":{\"shortName\":\"G\"}}");
  json += "]}]}]}";
  const uint32_t followed[] = {100, 101, 102, 103, 104, 105, 106};
  GolfBoard nb;
  CHECK(parse_golf(json, League::PGA, followed, 7, nb));
  CHECK_EQ(nb.rows.size(), (size_t) kGolfRowsMax);
  CHECK_EQ(nb.rows.back().id, 106u);

  // Only the first competition is read: the second's golfers and round
  // are left out.
  json = R"({"events":[{"competitions":[
    {"competitors":[{"id":"1","order":1,"athlete":{"shortName":"A. First"}}]},
    {"competitors":[{"id":"2","order":1,"athlete":{"shortName":"B. Second"}},
                    {"id":"3","order":2,"athlete":{"shortName":"C. Third"}}],"status":{"period":3}}]}]})";
  GolfBoard cb;
  CHECK(parse_golf(json, League::PGA, nullptr, 0, cb));
  CHECK_EQ((int) cb.field, 1);
  CHECK_EQ(cb.rows.size(), (size_t) 1);
  CHECK_EQ(cb.rows[0].id, 1u);
  CHECK_EQ((int) cb.round, 0);

  // A repeated key replaces the first, as in a whole-document read: a
  // second "events" list starts the pick over, and a second "competitions"
  // that isn't a list leaves the event with no field.
  json = R"({"events":[{"name":"First Live","status":{"type":{"state":"in"}},"competitions":[{"competitors":[
      {"id":"1","order":1,"athlete":{"shortName":"A. A"}}]}]}],
    "events":[{"name":"Second","status":{"type":{"state":"post"}},"competitions":[{"competitors":[
      {"id":"2","order":1,"athlete":{"shortName":"B. B"}}]}]}]})";
  GolfBoard eb2;
  CHECK(parse_golf(json, League::PGA, nullptr, 0, eb2));
  CHECK_EQ(std::string(eb2.event), std::string("Second"));
  json = R"({"events":[
    {"name":"Cleared","competitions":[{"competitors":[{"id":"1","order":1,"athlete":{"shortName":"A. A"}}],
      "status":{"period":2}}],"competitions":{"note":1}},
    {"name":"Kept","competitions":[{"competitors":[{"id":"2","order":1,"athlete":{"shortName":"B. B"}}]}]}]})";
  GolfBoard kb;
  CHECK(parse_golf(json, League::PGA, nullptr, 0, kb));
  CHECK_EQ(std::string(kb.event), std::string("Kept"));

  // A golfer's lines past kGolfLines rounds are left out: round 9 of nine
  // reads as no score yet, round 8 as its own.
  std::string lines;
  for (int round = 1; round <= 9; round++)
    lines += std::string(round > 1 ? "," : "") + "{\"period\":" + std::to_string(round) + ",\"displayValue\":\"-" +
             std::to_string(round) + "\",\"linescores\":[{},{}]}";
  for (int round : {8, 9}) {
    json = R"({"events":[{"competitions":[{"competitors":[{"id":"1","order":1,"athlete":{"shortName":"A. A"},"linescores":[)" +
           lines + R"(]}],"status":{"period":)" + std::to_string(round) + "}}]}]}";
    GolfBoard pb;
    CHECK(parse_golf(json, League::PGA, nullptr, 0, pb));
    CHECK_EQ(std::string(pb.rows[0].today), std::string(round == 8 ? "-8" : ""));
    CHECK_EQ((int) pb.rows[0].thru, round == 8 ? 2 : 0);
  }

  // Keys and strings with escapes, a key with no quotes and one written
  // with \u: the same as a whole-document read takes them.
  json = R"({"we\"ird\\key":"va\"l\\ue }]",'single':'q\'s',
    "events":[{"name":"va\"l\\ue }]","x\"y":{"a\\":"}"},competitions:[{"c\\\"":1,
      "competitors":[{"id":"1","order":1,"athlete":{"shortName":"A. A"}}]}]}]})";
  GolfBoard xb;
  GolfStream xin{json};
  CHECK(parse_golf(xin, League::PGA, nullptr, 0, xb));
  CHECK_EQ(std::string(xb.event), std::string("va\"l\\ue }]"));
  CHECK_EQ(xb.rows.size(), (size_t) 1);

  // A number or a word runs only as far as ArduinoJson reads one, and an
  // event field that must be read needs a real number. Each document reads
  // once its bad value is made good.
  const std::string field = R"("competitions":[{"competitors":[{"order":1,"athlete":{"shortName":"A"}}]}])";
  const std::pair<const char *, const char *> values[] = {
      {R"("x":1"y",)", R"("x":1,)"}, {R"("x":tru,)", R"("x":true,)"}, {R"("x":1{},)", R"("x":1,)"},
      {R"("x":5[1],)", R"("x":5,)"}, {R"("name":1.2.3,)", R"("name":1.2,)"}};
  for (const auto &v : values) {
    json = R"({"events":[{)" + std::string(v.first) + field + "}]}";
    CHECK(!parse_golf(json, League::PGA, nullptr, 0, no));
    json = R"({"events":[{)" + std::string(v.second) + field + "}]}";
    CHECK(parse_golf(json, League::PGA, nullptr, 0, no));
  }
  json = R"({"x":-1.5e3,"y":null,"events":[{"name":12,"date":false,"competitions":[{"competitors":[
    {"order":1,"athlete":{"shortName":"A"}}]}]}]})";
  GolfBoard sb2;
  CHECK(parse_golf(json, League::PGA, nullptr, 0, sb2));
  CHECK_EQ(std::string(sb2.event), std::string(""));
}

static void test_rankings() {
  CHECK_EQ(rankings_url(League::NCAA),
           std::string("https://sports.core.api.espn.com/v2/sports/football/leagues/college-football/rankings/1"));
  CHECK_EQ(rankings_url(League::MCBB),
           std::string("https://sports.core.api.espn.com/v2/sports/basketball/leagues/mens-college-basketball/rankings/1"));
  set_core_root("http://192.168.1.103:8191/v2/sports/");
  CHECK_EQ(rankings_url(League::NCAA), std::string("http://192.168.1.103:8191/v2/sports/football/leagues/college-football/rankings/1"));
  set_core_root("https://sports.core.api.espn.com/v2/sports/");
  CHECK_EQ(top25_ref_id("http://sports.core.api.espn.com/v2/sports/football/leagues/college-football/seasons/2026/teams/2390?lang=en"), 2390u);
  CHECK_EQ(top25_ref_id("http://x/teams/?lang=en"), 0u);
  CHECK_EQ(top25_ref_id("http://x/athletes/12"), 0u);
  CHECK_EQ(top25_ref_id(nullptr), 0u);
  CHECK_EQ(top25_ref_id("/teams/99999999999"), 0u);

  // Football, week 9: Miami first, a tie at 20, two teams new to the poll.
  std::string cfb = slurp("fixtures/rankings_cfb_20261025.json");
  Poll f;
  CHECK(parse_rankings(cfb, f));
  CHECK_EQ(f.rows.size(), (size_t) 25);
  CHECK_EQ(f.date, parse_iso8601_z("2026-10-25T07:00Z"));
  CHECK_EQ(std::string(f.when), std::string("WK 9"));
  CHECK_EQ((int) f.rows[0].rank, 1);
  CHECK_EQ(f.rows[0].id, 2390u);
  CHECK_EQ(std::string(f.rows[0].rec), std::string("7-0"));
  CHECK_EQ((int) f.rows[1].prev, 3);
  CHECK_EQ((int) f.rows[19].rank, 20);
  CHECK_EQ((int) f.rows[20].rank, 20);
  CHECK_EQ((int) f.rows[23].prev, 0);
  // Every ranked team has an abbreviation on the panel.
  for (const auto &r : f.rows)
    CHECK(std::string(top25_abbr(League::NCAA, r.id)) != "?");
  CHECK_EQ(top25_header(League::NCAA, f), std::string("CFB AP WK 9"));
  CHECK_EQ(top25_row(League::NCAA, f.rows[0]), std::string("MIA  7-0"));
  CHECK_EQ(top25_row(League::NCAA, f.rows[9]), std::string("ALA  6-2"));
  CHECK_EQ(top25_ranks(f, 0, 1, 0), std::string(" 1\n 2\n 3\n 4\n 5"));
  CHECK_EQ(top25_ranks(f, 0, 2, 1), std::string(" 6\n 7\n 8\n 9\n10"));
  CHECK_EQ(top25_ranks(f, 2, 2, 1), std::string(""));
  // Five rows to a column: five pages on a single panel, three on a wide one.
  CHECK_EQ(top25_pages(f, 1), 5u);
  CHECK_EQ(top25_pages(f, 2), 3u);
  CHECK_EQ(top25_column(League::NCAA, f, 0, 1, 0),
           std::string("MIA  7-0\nOSU  6-1\nUGA  6-1\nIU   7-1\nND   6-1"));
  CHECK_EQ(top25_column(League::NCAA, f, 0, 2, 1), top25_column(League::NCAA, f, 1, 1, 0));
  CHECK_EQ(top25_column(League::NCAA, f, 2, 2, 0), top25_column(League::NCAA, f, 4, 1, 0));
  CHECK_EQ(top25_column(League::NCAA, f, 2, 2, 1), std::string(""));
  for (uint32_t pg = 0; pg < 5; pg++) {
    std::string col = top25_column(League::NCAA, f, pg, 1, 0);
    size_t at = 0;
    while (at <= col.size()) {
      size_t nl = col.find('\n', at);
      size_t len = (nl == std::string::npos ? col.size() : nl) - at;
      CHECK(len <= 9);  // with the rank and a space, 12 letters of a 5x8 font fit 62 px
      if (nl == std::string::npos)
        break;
      at = nl + 1;
    }
  }
  // Fresh for 50 days after it came out, not with no clock.
  CHECK(top25_fresh(f, f.date + 3600));
  CHECK(top25_fresh(f, f.date + kTop25StaleSecs));
  CHECK(!top25_fresh(f, f.date + kTop25StaleSecs + 1));
  CHECK(!top25_fresh(f, 0));
  CHECK(!top25_fresh(Poll{}, f.date));

  // Basketball's preseason poll: every record 0-0, left off the row.
  std::string cbb = slurp("fixtures/rankings_mcbb_20261019.json");
  Poll b;
  CHECK(parse_rankings(cbb, b));
  CHECK_EQ(b.rows.size(), (size_t) 25);
  CHECK_EQ(std::string(b.when), std::string("PRE"));
  CHECK_EQ(top25_header(League::MCBB, b), std::string("CBB AP PRE"));
  for (const auto &r : b.rows)
    CHECK(std::string(top25_abbr(League::MCBB, r.id)) != "?");
  CHECK_EQ(top25_row(League::MCBB, b.rows[0]), std::string("FLA"));

  // Late in a basketball season: 23-11 beside a four letter name. Every letter
  // is on the screen, the last one's lit pixels (4 of its 5) included, and the
  // columns don't touch. Worked out by hand from the letter counts.
  Poll march;
  for (int i = 0; i < 25; i++) {
    RankRow r;
    r.rank = (uint8_t) (i + 1);
    r.id = 130;  // MICH
    strcpy(r.rec, i == 15 ? "23-11" : i > 18 ? "22-9" : "30-4");
    march.rows.push_back(r);
  }
  CHECK_EQ(top25_row(League::MCBB, march.rows[15]), std::string("MICH 23-11"));
  for (int width : {64, 128, 192})
    for (uint32_t cols : {1u, 2u}) {
      if ((cols == 2) != (width >= 128))
        continue;
      for (uint32_t pg = 0; pg < top25_pages(march, cols); pg++) {
        const bool longest = cols == 2 ? pg == 1 : pg == 3;  // the page with the 16th
        const Top25Place at = top25_place(march, pg, cols, width);
        const int letters = longest ? 10 : 9;
        for (uint32_t c = 0; c < cols; c++) {
          CHECK(at.rank_x[c] >= 0 && at.row_x[c] >= at.rank_x[c] + 10);
          const int end = at.row_x[c] + letters * 5 - 1;
          CHECK(end <= (c == 0 && cols == 2 ? at.rank_x[1] - 2 : width));
        }
        if (!longest) {  // where it has always been
          CHECK_EQ(at.rank_x[0], cols == 2 ? width / 2 - 62 : 1);
          CHECK_EQ(at.row_x[0], at.rank_x[0] + 15);
        }
        if (cols == 2)
          CHECK_EQ(at.row_x[1] - at.rank_x[1], at.row_x[0] - at.rank_x[0]);
      }
    }

  // The poll's name for the header.
  char when[8];
  top25_when("Week 15", false, when);
  CHECK_EQ(std::string(when), std::string("WK 15"));
  top25_when("Final Rankings", false, when);
  CHECK_EQ(std::string(when), std::string("FINAL"));
  top25_when("Week 16", true, when);
  CHECK_EQ(std::string(when), std::string("FINAL"));
  Poll final_poll;
  memcpy(final_poll.when, when, sizeof(when));
  CHECK_EQ(top25_header(League::NCAA, final_poll), std::string("CFB AP FINAL"));
  CHECK_EQ(top25_header(League::MCBB, final_poll), std::string("CBB AP FINAL"));
  top25_when("Bowls", false, when);
  CHECK_EQ(std::string(when), std::string(""));
  Poll none;
  none.rows.push_back(RankRow{});
  CHECK_EQ(top25_header(League::NCAA, none), std::string("CFB AP TOP 25"));

  // A record that isn't digits and dashes, or is too long, is left off;
  // a row without a rank or a team is skipped; ranks past 25 are dropped.
  std::string odd = R"({"date":"2026-10-25T07:00Z","occurrence":{"displayValue":"Week 9"},"ranks":[)"
                    R"J({"current":1,"record":{"summary":"7-0 (5-0)"},"team":{"$ref":"x/teams/2390?a"}},)J"
                    R"({"current":0,"team":{"$ref":"x/teams/194"}},)"
                    R"({"current":2,"record":{"summary":"7-0"}},)"
                    R"({"current":3,"previous":250,"record":{"summary":"123-45-6"},"team":{"$ref":"x/teams/9999"}}]})";
  Poll o;
  CHECK(parse_rankings(odd, o));
  CHECK_EQ(o.rows.size(), (size_t) 2);
  CHECK_EQ(std::string(o.rows[0].rec), std::string(""));
  CHECK_EQ(std::string(o.rows[1].rec), std::string(""));
  CHECK_EQ((int) o.rows[1].prev, 0);
  CHECK_EQ(top25_row(League::NCAA, o.rows[1]), std::string("?"));
  std::string many = R"({"date":"2026-10-25T07:00Z","ranks":[)";
  for (int i = 1; i <= 30; i++)
    many += std::string(i > 1 ? "," : "") + R"({"current":)" + std::to_string(i) + R"(,"team":{"$ref":"x/teams/2390"}})";
  many += "]}";
  Poll m;
  CHECK(parse_rankings(many, m));
  CHECK_EQ(m.rows.size(), (size_t) kTop25Max);
  // A tie at 25 keeps both teams.
  std::string tie = R"({"date":"2026-10-25T07:00Z","ranks":[)";
  for (int i = 1; i <= 27; i++)
    tie += std::string(i > 1 ? "," : "") + R"({"current":)" + std::to_string(i > 25 ? 25 + (i - 26) * 2 : i) +
           R"(,"team":{"$ref":"x/teams/2390"}})";
  tie += "]}";
  Poll t25;
  CHECK(parse_rankings(tie, t25));
  CHECK_EQ(t25.rows.size(), (size_t) 26);
  if (t25.rows.size() == 26)
    CHECK_EQ((int) t25.rows[25].rank, 25);
  Poll keep = f;
  std::string empty = R"({"date":"2026-10-25T07:00Z","ranks":[]})";
  CHECK(!parse_rankings(empty, keep));
  std::string broken = "{\"ranks\":[{\"current\":1";
  CHECK(!parse_rankings(broken, keep));
  CHECK_EQ(keep.rows.size(), (size_t) 25);  // a failed parse leaves the poll alone

  // Football and basketball take turns; one alone takes every turn.
  CHECK_EQ(top25_next(0, -1), -1);
  CHECK_EQ(top25_next(3, -1), 0);
  CHECK_EQ(top25_next(3, 0), 1);
  CHECK_EQ(top25_next(3, 1), 0);
  CHECK_EQ(top25_next(1, 0), 0);
  CHECK_EQ(top25_next(2, 1), 1);
  CHECK_EQ(top25_next(2, 0), 1);
}

static void test_countdown() {
  const int64_t m = 60, h = 3600, d = 24 * 3600;
  // Days and hours a day or more out, hours and minutes under a day, then
  // minutes. Minutes round up, so the last minute reads 1m.
  CHECK_EQ(countdown_text(2 * d + 14 * h + 30 * m), std::string("2d 14h"));
  CHECK_EQ(countdown_text(d), std::string("1d 0h"));
  CHECK_EQ(countdown_text(d - 1), std::string("1d 0h"));
  CHECK_EQ(countdown_text(d - m), std::string("23h 59m"));
  CHECK_EQ(countdown_text(14 * h + 5 * m), std::string("14h 05m"));
  CHECK_EQ(countdown_text(14 * h + 4 * m + 1), std::string("14h 05m"));
  CHECK_EQ(countdown_text(h), std::string("1h 00m"));
  CHECK_EQ(countdown_text(45 * m), std::string("45m"));
  CHECK_EQ(countdown_text(1), std::string("1m"));
  CHECK_EQ(countdown_text(0), std::string(""));
  CHECK_EQ(countdown_text(-5), std::string(""));
  CHECK_EQ(countdown_text(245 * d + 3 * h), std::string("245d 3h"));
  CHECK_EQ(countdown_text(1000 * d + 3 * h), std::string("1000d"));

  // The card's digits: counting down, "Today" through the custom day, then over.
  const int64_t at = 1797724800;  // any midnight
  CHECK_EQ(countdown_card_text(at, at + d, at - 2 * h), std::string("2h 00m"));
  CHECK_EQ(countdown_card_text(at, at + d, at), std::string("Today"));
  CHECK_EQ(countdown_card_text(at, at + d, at + d - 1), std::string("Today"));
  CHECK_EQ(countdown_card_text(at, at + d, at + d), std::string(""));
  // A kickoff ends the card at once.
  CHECK_EQ(countdown_card_text(at, at, at), std::string(""));

  CHECK_EQ(matchup_line("DAL", "PHI", true), std::string("DAL vs PHI"));
  CHECK_EQ(matchup_line("DAL", "PHI", false), std::string("DAL at PHI"));
  CHECK_EQ(matchup_line("", "PHI", false), std::string("at PHI"));
  CHECK_EQ(matchup_line("DAL", "", true), std::string("Next game"));
  // A neutral site says "vs" whichever side ESPN calls home.
  CHECK_EQ(matchup_line("ASU", "SMU", false, true), std::string("ASU vs SMU"));
  CHECK_EQ(matchup_line("ASU", "SMU", true, true), std::string("ASU vs SMU"));
  CHECK_EQ(matchup_line("", "SMU", false, true), std::string("vs SMU"));
  CHECK_EQ(matchup_line("ASU", "", false, true), std::string("Next game"));
  CHECK_EQ(matchup_line("DAL", "PHI", false, false), std::string("DAL at PHI"));

  uint32_t ymd = 1;
  CHECK(parse_countdown_date("2026-12-25", ymd) && ymd == 20261225u);
  CHECK(parse_countdown_date("", ymd) && ymd == 0u);
  CHECK(parse_countdown_date("none", ymd) && ymd == 0u);
  CHECK(parse_countdown_date("2028-02-29", ymd) && ymd == 20280229u);
  CHECK(!parse_countdown_date("2027-02-29", ymd));
  CHECK(!parse_countdown_date("2026-04-31", ymd));
  CHECK(!parse_countdown_date("2026-13-01", ymd));
  CHECK(!parse_countdown_date("2026-00-10", ymd));
  CHECK(!parse_countdown_date("1999-12-31", ymd));
  CHECK(!parse_countdown_date("2026-1-5", ymd));
  CHECK(!parse_countdown_date("2026/12/25", ymd));
  CHECK(!parse_countdown_date("2026-12-2x", ymd));
  CHECK_EQ(countdown_date_text(20261225), std::string("2026-12-25"));
  CHECK_EQ(countdown_date_text(20270305), std::string("2027-03-05"));
  CHECK_EQ(countdown_date_text(0), std::string(""));
  CHECK_EQ(countdown_day_label(20261225), std::string("Dec 25"));
  CHECK_EQ(countdown_day_label(20270305), std::string("Mar 5"));

  CHECK_EQ(countdown_name("  Christmas  "), std::string("Christmas"));
  CHECK_EQ(countdown_name("Line\nbreak"), std::string("Linebreak"));
  CHECK_EQ(countdown_name("   "), std::string(""));
  // Emoji are left out, not drawn as '?', and leave no double space.
  CHECK_EQ(countdown_name("Xmas \xf0\x9f\x8e\x84 Eve"), std::string("Xmas Eve"));
  CHECK_EQ(countdown_name("\xf0\x9f\x8e\x82 Birthday"), std::string("Birthday"));
  CHECK_EQ(countdown_name("Go \xe2\x9a\xbd\xef\xb8\x8f"), std::string("Go"));
  CHECK_EQ(countdown_name("Fianc\xc3\xa9 day"), std::string("Fianc\xc3\xa9 day"));
  CHECK_EQ(countdown_name("The day the season finally starts"), std::string("The day the season f"));
  CHECK_EQ(countdown_name("Graduation day Rena\xc3\xa9"), std::string("Graduation day Rena"));
  CHECK_EQ(countdown_name("Graduation day Ren\xc3\xa9"), std::string("Graduation day Ren\xc3\xa9"));
  CHECK_EQ(countdown_name("Nineteen characters x"), std::string("Nineteen characters"));
  CHECK_EQ(countdown_name("Caf\xe9 day"), std::string("Caf day"));
  CHECK_EQ(countdown_name("Half \xc3"), std::string("Half"));
  CHECK_EQ(countdown_name("\x80\xbf" "Opening Day"), std::string("Opening Day"));

  // My team: the next game's card and its countdown take 10 s turns, the
  // custom countdown the last turn of each minute, on the wall clock.
  const int64_t min0 = 1797724800;  // a whole minute
  CHECK(countdown_turn(min0, true, false) == CountdownCard::NONE);
  CHECK(countdown_turn(min0 + 9, true, false) == CountdownCard::NONE);
  CHECK(countdown_turn(min0 + 10, true, false) == CountdownCard::NEXT);
  CHECK(countdown_turn(min0 + 19, true, false) == CountdownCard::NEXT);
  CHECK(countdown_turn(min0 + 20, true, false) == CountdownCard::NONE);
  CHECK(countdown_turn(min0 + 55, true, false) == CountdownCard::NEXT);
  CHECK(countdown_turn(min0 + 55, true, true) == CountdownCard::CUSTOM);
  CHECK(countdown_turn(min0 + 50, false, true) == CountdownCard::CUSTOM);
  CHECK(countdown_turn(min0 + 49, false, true) == CountdownCard::NONE);
  CHECK(countdown_turn(min0 + 10, false, false) == CountdownCard::NONE);
  CHECK(custom_turn(min0 + 59) && !custom_turn(min0 + 60));

  // Favorites: a card with a countdown keeps its turn for both halves.
  FavRules r;
  r.dwell_s = kCountdownTurnS;
  r.countdown_s = kCountdownTurnS;
  const int64_t T = 1000000;
  std::vector<FavGame> idle = {fav(GameState::PRE, T + 86400), fav(GameState::PRE, T + 2 * 86400)};
  idle[0].countdown = true;
  CHECK_EQ(pick_favorite(idle, T + 10, r, 0, T, -1).index, 0);
  CHECK_EQ(pick_favorite(idle, T + 19, r, 0, T, -1).index, 0);
  CHECK_EQ(pick_favorite(idle, T + 20, r, 0, T, -1).index, 1);
  // One without keeps the plain dwell.
  CHECK_EQ(pick_favorite(idle, T + 10, r, 1, T, -1).index, 0);
  CHECK(!pick_favorite(idle, T + 20, r, 0, T, -1).again);
  // A playlist of one comes back to its own card when the turn is over, and
  // says so, so the card goes back up before its countdown.
  std::vector<FavGame> one = {idle[0]};
  CHECK(!pick_favorite(one, T + 19, r, 0, T, -1).again);
  FavChoice back = pick_favorite(one, T + 20, r, 0, T, -1);
  CHECK_EQ(back.index, 0);
  CHECK(back.again);
  CHECK(!pick_favorite(one, T + 25, r, 0, T + 20, -1).again);
}

// The panel's clock in a POSIX timezone, as night_skip_until() is given it
static int32_t tz_offset_at(int64_t epoch) {
  time_t t = (time_t) epoch;
  struct tm lt{};
  localtime_r(&t, &lt);
  return (int32_t) lt.tm_gmtoff;
}

// A night skipped across the nights the clocks change, in US Central: it
// ends at the real end time, by the wall clock, either way.
static void test_night_skip_clock_change(NightPrefs p) {
  const char *was = getenv("TZ");
  std::string saved = was != nullptr ? was : "";
  setenv("TZ", "CST6CDT,M3.2.0,M11.1.0", 1);
  tzset();
  auto skip = [&](const char *at) {
    const int64_t t = parse_iso8601_z(at);
    time_t tt = (time_t) t;
    struct tm lt{};
    localtime_r(&tt, &lt);
    return night_skip_until(p, t, lt.tm_hour * 60 + lt.tm_min, lt.tm_sec, tz_offset_at);
  };
  p.on = 1;
  p.start = 23 * 60;
  p.end = 7 * 60;
  // Back an hour at 2 AM CDT on Nov 1, 2026 (7:00 UTC). 7 AM CST is 13:00 UTC.
  const int64_t seven_cst = parse_iso8601_z("2026-11-01T13:00Z");
  CHECK_EQ(skip("2026-11-01T04:30:20Z"), seven_cst);  // 11:30:20 PM CDT
  CHECK_EQ(skip("2026-11-01T06:30Z"), seven_cst);     // 1:30 AM CDT, the first time
  CHECK_EQ(skip("2026-11-01T07:30Z"), seven_cst);     // 1:30 AM CST, the second time
  CHECK_EQ(skip("2026-11-01T09:00Z"), seven_cst);     // 3:00 AM CST, after the change
  // The night after: no change in it, 7 AM CST on Nov 2.
  CHECK_EQ(skip("2026-11-02T05:00Z"), parse_iso8601_z("2026-11-02T13:00Z"));
  // Forward an hour at 2 AM CST on Mar 14, 2027 (8:00 UTC). 7 AM CDT is 12:00 UTC.
  const int64_t seven_cdt = parse_iso8601_z("2027-03-14T12:00Z");
  CHECK_EQ(skip("2027-03-14T05:00Z"), seven_cdt);  // 11:00 PM CST
  CHECK_EQ(skip("2027-03-14T07:30Z"), seven_cdt);  // 1:30 AM CST
  CHECK_EQ(skip("2027-03-14T09:00Z"), seven_cdt);  // 4:00 AM CDT
  // An end of 2:30 AM, which Mar 14 never reaches: not before 3 AM CDT, and
  // by then the clock is outside the hours.
  p.end = 2 * 60 + 30;
  CHECK(skip("2027-03-14T05:00Z") >= parse_iso8601_z("2027-03-14T08:00Z"));
  // An end of 1:30 AM on Nov 1 comes twice: the skip runs to the second,
  // in standard time, from either pass of the hour before it.
  p.end = 60 + 30;
  const int64_t second_130 = parse_iso8601_z("2026-11-01T07:30Z");
  CHECK_EQ(skip("2026-11-01T04:00Z"), second_130);  // 11:00 PM CDT
  CHECK_EQ(skip("2026-11-01T06:10Z"), second_130);  // 1:10 AM CDT
  CHECK_EQ(skip("2026-11-01T07:10Z"), second_130);  // 1:10 AM CST
  // Between the two passes the clock reads 1:30 to 1:59, outside the hours,
  // and the skip holds through to the second 1:30.
  CHECK(!night_skip_over(p, 60 + 45, parse_iso8601_z("2026-11-01T06:45Z"), second_130, tz_offset_at));
  CHECK(!night_skip_over(p, 60 + 15, parse_iso8601_z("2026-11-01T07:15Z"), second_130, tz_offset_at));
  CHECK(night_skip_over(p, 60 + 30, second_130, second_130, tz_offset_at));
  // A start of 1:30 AM comes twice too. A skip in the first pass runs on
  // while the clock reads 1:00 to 1:29 again, with more than an hour to go.
  {
    NightPrefs twice = p;
    twice.start = 60 + 30;
    twice.end = 7 * 60;
    CHECK(!night_skip_over(twice, 60 + 30, parse_iso8601_z("2026-11-01T06:30Z"), seven_cst, tz_offset_at));
    CHECK(!night_skip_over(twice, 60, parse_iso8601_z("2026-11-01T07:00Z"), seven_cst, tz_offset_at));
    CHECK(!night_skip_over(twice, 60 + 29, parse_iso8601_z("2026-11-01T07:29Z"), seven_cst, tz_offset_at));
    CHECK(!night_skip_over(twice, 60 + 30, parse_iso8601_z("2026-11-01T07:30Z"), seven_cst, tz_offset_at));
    CHECK(night_skip_over(twice, 7 * 60, seven_cst, seven_cst, tz_offset_at));
    // Outside the hours at any other time it is over: the first 1:15 AM of
    // that night, and 1:15 AM on a night with no clock change.
    CHECK(night_skip_over(twice, 60 + 15, parse_iso8601_z("2026-11-01T06:15Z"), seven_cst, tz_offset_at));
    CHECK(night_skip_over(twice, 60 + 15, parse_iso8601_z("2026-11-02T07:15Z"),
                          parse_iso8601_z("2026-11-02T13:00Z"), tz_offset_at));
  }
  // An end of 1:00 AM is the first moment the clock goes back to.
  p.end = 60;
  CHECK_EQ(skip("2026-11-01T04:00Z"), parse_iso8601_z("2026-11-01T07:00Z"));
  // An end of 12:59 AM comes once.
  p.end = 59;
  CHECK_EQ(skip("2026-11-01T04:00Z"), parse_iso8601_z("2026-11-01T05:59Z"));
  if (saved.empty())
    unsetenv("TZ");
  else
    setenv("TZ", saved.c_str(), 1);
  tzset();
}

static void test_night() {
  // Times as the page's fields send them
  CHECK_EQ(night_parse_time("23:00"), 23 * 60);
  CHECK_EQ(night_parse_time("7:05"), 7 * 60 + 5);
  CHECK_EQ(night_parse_time("00:00"), 0);
  CHECK_EQ(night_parse_time("23:59"), 23 * 60 + 59);
  CHECK_EQ(night_parse_time("24:00"), -1);
  CHECK_EQ(night_parse_time("12:60"), -1);
  CHECK_EQ(night_parse_time("12:5"), -1);
  CHECK_EQ(night_parse_time("123:00"), -1);
  CHECK_EQ(night_parse_time(":30"), -1);
  CHECK_EQ(night_parse_time("1a:00"), -1);
  CHECK_EQ(night_parse_time("11 PM"), -1);
  CHECK_EQ(night_parse_time(""), -1);
  CHECK_EQ(night_time_text(7 * 60), std::string("07:00"));
  CHECK_EQ(night_time_text(23 * 60 + 30), std::string("23:30"));
  CHECK_EQ(night_clock12(7 * 60), std::string("7:00 AM"));
  CHECK_EQ(night_clock12(0), std::string("12:00 AM"));
  CHECK_EQ(night_clock12(12 * 60 + 5), std::string("12:05 PM"));
  CHECK_EQ(night_clock12(23 * 60 + 30), std::string("11:30 PM"));

  // Across midnight, and inside one day
  CHECK(night_window(23 * 60, 7 * 60, 23 * 60));
  CHECK(night_window(23 * 60, 7 * 60, 2 * 60));
  CHECK(!night_window(23 * 60, 7 * 60, 7 * 60));  // over at the end minute
  CHECK(!night_window(23 * 60, 7 * 60, 12 * 60));
  CHECK(night_window(60, 6 * 60, 3 * 60));
  CHECK(!night_window(60, 6 * 60, 23 * 60));
  CHECK(!night_window(8 * 60, 8 * 60, 8 * 60));  // same start and end: never
  {
    // A change to the same start and end keeps the hours the schedule had.
    NightPrefs now = night_defaults(), next = now;
    next.start = 23 * 60;
    next.end = 23 * 60;
    next.on = 1;
    CHECK(night_keep_hours(next, now));
    CHECK_EQ(next.start, now.start);
    CHECK_EQ(next.end, now.end);
    CHECK_EQ(next.on, 1);  // the rest of the change stands
    next.start = 22 * 60;
    next.end = 6 * 60;
    CHECK(!night_keep_hours(next, now));
    CHECK_EQ(next.start, 22 * 60);
    CHECK_EQ(next.end, 6 * 60);
  }

  NightPrefs p = night_defaults();
  CHECK(!p.on);
  CHECK_EQ((int) p.start, 23 * 60);
  CHECK_EQ((int) p.end, 7 * 60);
  CHECK(!p.screen_off);
  CHECK_EQ((int) p.level, (int) kNightLevelDefault);
  const int late = 2 * 60;
  CHECK(night_state(p, true, late, false) == Night::DAY);  // off out of the box
  p.on = 1;
  CHECK(night_state(p, true, late, false) == Night::DIM);
  CHECK(night_state(p, true, 12 * 60, false) == Night::DAY);
  CHECK(night_state(p, false, late, false) == Night::DAY);  // no clock yet: never dark
  CHECK(night_state(p, true, late, true) == Night::GAME);
  p.screen_off = 1;
  CHECK(night_state(p, true, late, false) == Night::DARK);
  CHECK(night_state(p, true, late, true) == Night::DARK);  // a live game doesn't light it
  // A skipped night is lit, live game or not, and only inside its hours
  CHECK(night_state(p, true, late, false, true) == Night::SKIPPED);
  CHECK(night_state(p, true, late, true, true) == Night::SKIPPED);
  CHECK(night_state(p, true, 12 * 60, false, true) == Night::DAY);
  CHECK(night_state(p, false, late, false, true) == Night::DAY);
  // A skip is over at its end, with the schedule off, or outside the hours
  // with more than an hour to go (new hours that leave the night).
  {
    const int64_t t = 1792000000;
    NightUtcOffset fixed = [](int64_t) -> int32_t { return -5 * 3600; };
    CHECK(!night_skip_over(p, late, t, t + 3600 * 5, fixed));
    CHECK(night_skip_over(p, late, t + 3600 * 5, t + 3600 * 5, fixed));
    NightPrefs off = p;
    off.on = 0;
    CHECK(night_skip_over(off, late, t, t + 3600 * 5, fixed));
    CHECK(night_skip_over(p, 12 * 60, t, t + 3600 * 5, fixed));
  }
  CHECK(night_holding(Night::DIM));
  CHECK(night_holding(Night::DARK));
  CHECK(!night_holding(Night::GAME));
  CHECK(!night_holding(Night::SKIPPED));
  CHECK(!night_holding(Night::DAY));
  CHECK_EQ(std::string(night_word(Night::SKIPPED)), std::string("skipped"));
  {
    // Skipped until the end of the hours it was in: 7 AM, from 11:30:20 PM
    // or 2:00:45 AM, and 6 AM inside a 1 AM to 6 AM night.
    const int64_t t = 1792000000;
    NightUtcOffset fixed = [](int64_t) -> int32_t { return -5 * 3600; };
    CHECK_EQ(night_skip_until(p, t, 23 * 60 + 30, 20, fixed), t - 20 + (int64_t) (7 * 60 + 30) * 60);
    CHECK_EQ(night_skip_until(p, t, 2 * 60, 45, fixed), t - 45 + (int64_t) (5 * 60) * 60);
    NightPrefs early = p;
    early.start = 60;
    early.end = 6 * 60;
    CHECK_EQ(night_skip_until(early, t, 3 * 60 + 59, 0, fixed), t + (int64_t) (2 * 60 + 1) * 60);
  }
  test_night_skip_clock_change(p);

  p.level = 20;
  CHECK_EQ((int) night_brightness(128, Night::DIM, p), 20);
  CHECK_EQ((int) night_brightness(128, Night::DARK, p), 0);
  CHECK_EQ((int) night_brightness(128, Night::GAME, p), 128);
  CHECK_EQ((int) night_brightness(128, Night::DAY, p), 128);
  // The dim start after a brownout halves the night level too
  CHECK_EQ((int) dipped_brightness(night_brightness(128, Night::DIM, p), true), 10);
  CHECK_EQ(std::string(night_word(Night::DAY)), std::string(""));
  CHECK_EQ(std::string(night_word(Night::DARK)), std::string("off"));

  // A damaged blob goes back to the defaults field by field
  NightPrefs bad{};
  bad.on = 7;
  bad.start = 5000;
  bad.end = 6 * 60;
  bad.screen_off = 9;
  bad.level = 0;
  night_sanitize(bad);
  CHECK_EQ((int) bad.on, 1);
  CHECK_EQ((int) bad.start, (int) kNightStartDefault);
  CHECK_EQ((int) bad.end, 6 * 60);
  CHECK_EQ((int) bad.screen_off, 1);
  CHECK_EQ((int) bad.level, (int) kNightLevelDefault);
  static_assert(sizeof(NightPrefs) == 10, "NightPrefs is saved in flash: its size can't change");
}

static void test_wake() {
  CHECK_EQ(after_parse("scoreboard"), 0);
  CHECK_EQ(after_parse("off"), 1);
  CHECK_EQ(after_parse("clock"), 2);
  CHECK_EQ(after_parse("smartboard"), 3);
  CHECK_EQ(after_parse("effects"), 4);
  CHECK_EQ(after_parse("flights"), 5);
  CHECK_EQ(std::string(after_word((uint8_t) After::EFFECTS)), std::string("effects"));
  CHECK_EQ(after_parse("effect"), -1);
  CHECK_EQ(after_parse(""), -1);
  CHECK_EQ(std::string(after_word(9)), std::string("scoreboard"));
  CHECK_EQ(clamp_wake_lead(0), (int) kWakeLeadMin);
  CHECK_EQ(clamp_wake_lead(30), 30);
  CHECK_EQ(clamp_wake_lead(500), (int) kWakeLeadMax);
  static_assert(sizeof(WakePrefs) == 8, "WakePrefs is saved in flash: its size can't change");

  WakePrefs p = wake_defaults();
  CHECK(!p.on);
  CHECK_EQ((int) p.lead, 15);
  CHECK_EQ((int) p.after, (int) After::SCOREBOARD);
  {
    WakePrefs bad{};
    bad.on = 4;
    bad.lead = 200;
    bad.after = 7;
    bad.clock_look = 7;
    bad.clock_nodate = 4;
    bad.clock_wx = 9;
    wake_sanitize(bad);
    CHECK_EQ((int) bad.on, 1);
    CHECK_EQ((int) bad.lead, 15);
    CHECK_EQ((int) bad.after, 0);
    CHECK_EQ((int) bad.clock_look, 0);
    CHECK_EQ((int) bad.clock_nodate, 1);
    CHECK_EQ((int) bad.clock_wx, 1);
  }
  // Nobody has picked a look, on a new panel or with a blob from before there
  // were any: Ballpark sky. Every pick, Digital too, comes back as it was.
  CHECK_EQ((int) clk_look_from_saved(p.clock_look), (int) ClkLook::SKY);
  CHECK_EQ((int) clk_look_from_saved(WakePrefs{}.clock_look), (int) ClkLook::SKY);
  // The Clock's Weather is off until somebody turns it on, on a new panel and
  // with a blob from before the switch, whose byte was a spare 0
  CHECK_EQ((int) p.clock_wx, 0);
  CHECK_EQ((int) WakePrefs{}.clock_wx, 0);
  for (uint8_t look = 0; look < kClkLooks; look++) {
    WakePrefs picked = wake_defaults();
    picked.clock_look = clk_look_saved(look);
    wake_sanitize(picked);
    CHECK(picked.clock_look != 0);
    CHECK_EQ((int) clk_look_from_saved(picked.clock_look), (int) look);
  }

  const int64_t kick = 1792000000;
  CHECK(!wake_window(kick, kick - 16 * 60, 15));
  CHECK(wake_window(kick, kick - 15 * 60, 15));
  CHECK(wake_window(kick, kick + 3600, 15));  // still "pre" an hour after the listed start
  CHECK(!wake_window(kick, kick + kWakeLateS, 15));
  CHECK(!wake_window(0, kick, 15));

  WakeInputs in;
  in.clock_valid = true;
  in.has_team = true;
  in.kick = kick;
  in.linger_s = 30 * 60;
  in.kick_linger_s = 30 * 60;
  auto at = [&](int64_t t, bool live = false) {
    in.now = t;
    in.owner_live = live;
  };

  {
    // Off out of the box: no wake, no sleep, no clock, through a whole game.
    WakeState s;
    at(kick - 15 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    at(kick + 60, true);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    in.kick = kick + 7 * 86400;
    at(kick + 4 * 3600);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    at(kick + 5 * 3600);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    CHECK(!wake_clock(p, s, in));
    CHECK(!s.asleep);
    in.kick = kick;
  }

  p.on = 1;
  p.after = (uint8_t) After::OFF;
  {
    // 15 minutes out it wakes, once; the game goes live; the final lingers
    // 30 minutes and the panel goes off; the next game a week out wakes it.
    WakeState s;
    at(kick - 16 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    at(kick - 15 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::WAKE);
    at(kick - 14 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);  // the owner turned it off again: left off
    at(kick + 5 * 60, true);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    const int64_t final_at = kick + 3 * 3600;
    in.kick = kick + 7 * 86400;  // the board moves on to next week's game
    at(final_at);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    at(final_at + 29 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);  // the final is still up
    at(final_at + 30 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::SLEEP);
    CHECK(s.asleep);
    at(final_at + 31 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);  // once per final
    at(in.kick - 15 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::WAKE);
    CHECK(!s.asleep);
  }
  {
    // A doubleheader: game 2 is near when game 1's final has lingered, so
    // the panel stays on for it.
    WakeState s;
    in.kick = kick;
    in.linger_s = 10 * 60;
    at(kick - 3600, true);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    at(kick - 20 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    at(kick - 15 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::WAKE);
    at(kick - 10 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);  // linger over, next game near: no sleep
    CHECK(!s.asleep);
    in.linger_s = 30 * 60;
  }
  {
    // A dropped read that shows the game not live for a moment doesn't end it.
    WakeState s;
    in.kick = kick + 86400;
    at(kick, true);
    wake_step(p, s, in);
    at(kick + 60);
    wake_step(p, s, in);
    at(kick + 120, true);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    at(kick + 120 + 30 * 60, true);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    CHECK(!s.asleep);
  }
  {
    // Asleep, and a game goes live with no start to wake for (a TBD start):
    // it wakes. With wake off it stays off.
    WakeState s;
    s.asleep = true;
    in.kick = 0;
    at(kick, true);
    CHECK(wake_step(p, s, in) == WakeStep::WAKE);
    CHECK(!s.asleep);
    WakePrefs off = p;
    off.on = 0;
    WakeState s2;
    s2.asleep = true;
    CHECK(wake_step(off, s2, in) == WakeStep::NONE);
    CHECK(s2.asleep);
    in.kick = kick;
  }
  {
    // Wake off, After the game Off: the panel goes off after the final and
    // stays off.
    WakePrefs off = p;
    off.on = 0;
    WakeState s;
    in.kick = kick + 86400;
    at(kick, true);
    wake_step(off, s, in);
    at(kick + 3600);
    wake_step(off, s, in);
    at(kick + 3600 + 30 * 60);
    CHECK(wake_step(off, s, in) == WakeStep::SLEEP);
    at(in.kick - 15 * 60);
    CHECK(wake_step(off, s, in) == WakeStep::NONE);
    in.kick = kick;
  }
  {
    // No clock or no team: nothing, and a game that was ending is dropped.
    WakeState s;
    at(kick, true);
    wake_step(p, s, in);
    in.has_team = false;
    at(kick + 3600);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    CHECK_EQ(s.ended_at, (int64_t) 0);
    in.has_team = true;
    in.clock_valid = false;
    at(kick - 15 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    in.clock_valid = true;
  }

  {
    // Turn off, and the game the panel woke for is called off at its start:
    // the next one is tomorrow's. Minute by minute from the wake, 15 minutes
    // before the start; the minute the panel goes off, -1 for never.
    auto off_at = [&](auto &&change) {
      WakeState s;
      s.asleep = true;
      bool on = false;
      int off = -1;
      for (int m = 0; m < 10 * 60; m++) {
        in.kick = m < 15 ? kick : kick + 86400;
        in.power_on = on;
        at(kick + (m - 15) * 60);
        change(m);
        WakeStep step = wake_step(p, s, in);
        if (step == WakeStep::WAKE)
          on = true;
        if (step == WakeStep::SLEEP) {
          CHECK_EQ(off, -1);  // once
          off = m;
          on = false;
        }
        in.away = in.others = false;
      }
      in.power_on = true;
      in.kick = kick;
      return off;
    };
    CHECK_EQ(off_at([&](int) {}), 45);
    // Start not listed again at all
    CHECK_EQ(off_at([&](int m) { in.kick = m < 15 ? kick : 0; }), 45);
    // Never started, never called off: three hours after the start, then the wait
    CHECK_EQ(off_at([&](int m) { in.kick = m < 15 + 180 ? kick : 0; }), 15 + 180 + 30);
    // A read that lost the game for five minutes doesn't count
    CHECK_EQ(off_at([&](int m) { in.kick = m < 5 || (m >= 10 && m < 100) ? kick : 0; }), 130);
    // Live games on somebody else's game: the start can't be seen until it's over
    CHECK_EQ(off_at([&](int m) { in.others = m >= 5 && m < 120; }), 150);
    // Another page picked, then the Scoreboard again: the owner is using it
    CHECK_EQ(off_at([&](int m) { in.away = m == 20; }), -1);
    // The panel was on before the game came near: the wake didn't light it
    CHECK_EQ(off_at([&](int) { in.power_on = true; }), -1);
    // The owner turned it off and on again before the start
    CHECK_EQ(off_at([&](int m) { in.power_on = in.power_on && m != 5; }), -1);
    // and after it
    CHECK_EQ(off_at([&](int m) { in.power_on = in.power_on && m != 20; }), -1);
    // Any other After the game leaves the panel on
    p.after = (uint8_t) After::SCOREBOARD;
    CHECK_EQ(off_at([&](int) {}), -1);
    p.after = (uint8_t) After::OFF;

    // The wait is the league's of the game the panel woke for (a baseball
    // game's 10 minutes), whatever the owner's last live game was and
    // whatever tomorrow's game is.
    in.linger_s = 30 * 60;  // a football game was the last one live
    CHECK_EQ(off_at([&](int m) { in.kick_linger_s = m < 15 ? 10 * 60 : 30 * 60; }), 25);
    in.linger_s = 10 * 60;  // a baseball game was, and the wake was for football
    CHECK_EQ(off_at([&](int m) { in.kick_linger_s = m < 15 ? 30 * 60 : 10 * 60; }), 45);
    in.linger_s = 30 * 60;
    in.kick_linger_s = 30 * 60;

    // Another After the game while the game was called off, then Turn off
    // picked an hour on (or days on): the panel stays on.
    p.after = (uint8_t) After::CLOCK;
    CHECK_EQ(off_at([&](int m) {
               if (m == 60)
                 p.after = (uint8_t) After::OFF;
             }),
             -1);
    // Turn off picked while the start is still near: it waits, as if it had
    // been set all along.
    p.after = (uint8_t) After::SCOREBOARD;
    CHECK_EQ(off_at([&](int m) {
               if (m == 10)
                 p.after = (uint8_t) After::OFF;
             }),
             45);
    p.after = (uint8_t) After::OFF;
  }
  {
    // Turn off, the game the panel woke for called off, and the owner takes
    // the panel back between two of the wake's checks: another team or
    // playlist picked, or the panel turned off and on again. Neither shows
    // in the next check's inputs, so the panel calls wake_unlit itself.
    p.after = (uint8_t) After::OFF;
    auto off_at = [&](int take_at) {
      WakeState s;
      s.asleep = true;
      bool on = false;
      for (int m = 0; m < 10 * 60; m++) {
        in.kick = m < 15 ? kick : kick + 86400;
        in.power_on = on;
        at(kick + (m - 15) * 60);
        if (m == take_at)
          wake_unlit(s);
        WakeStep step = wake_step(p, s, in);
        if (step == WakeStep::WAKE)
          on = true;
        if (step == WakeStep::SLEEP)
          return m;
      }
      return -1;
    };
    CHECK_EQ(off_at(-1), 45);
    CHECK_EQ(off_at(5), -1);   // before the start
    CHECK_EQ(off_at(30), -1);  // during the wait
    in.power_on = true;
    in.kick = kick;
    // A final still up when the owner picks: only a lit panel's wait goes.
    WakeState s;
    s.ended_at = kick;
    s.linger_s = 30 * 60;
    wake_unlit(s);
    CHECK_EQ(s.ended_at, kick);
  }
  {
    // Turn off, and the Clock picked an hour into a game of the owner's that
    // ends at 2:30: the panel goes off 30 minutes after that final, not 30
    // minutes after the pick. Minute by minute, as the panel asks.
    auto off_at = [&](bool live_games) {
      WakeState s;
      in.kick = kick + 3 * 86400;
      for (int m = 0; m < 6 * 60; m++) {
        OwnerGames o;
        o.away = m >= 60;
        o.others = live_games;
        o.board = m < 150;                // read once a minute, so current
        o.followed = o.board && !o.away;  // a picked page follows nothing
        o.scan_board = live_games;        // and scans nothing: the last one had the game on
        at(kick + m * 60, owner_live_wake(o));
        if (wake_step(p, s, in) == WakeStep::SLEEP)
          return m;
      }
      return -1;
    };
    CHECK_EQ(off_at(false), 180);
    CHECK_EQ(off_at(true), 180);
    in.kick = kick;
  }
  {
    // Live games on somebody else's game with the owner's on too, then the
    // Clock: nothing reads that game's final, so the pick never counts as it.
    OwnerGames o;
    o.others = true;
    o.scan_other = true;
    CHECK(owner_live_wake(o));
    CHECK(owner_live_night(o));
    o.away = true;
    CHECK(owner_live_wake(o));
    CHECK(!owner_live_night(o));  // the night setting comes back
  }
  {
    // The night schedule with the Clock picked in Live games: bright while the
    // game on the board is on, and back to the night setting at its final.
    OwnerGames o;
    o.others = true;
    o.away = true;
    o.scan_board = true;
    o.board = true;
    CHECK(owner_live_night(o));
    o.board = false;
    CHECK(!owner_live_night(o));
    o.away = false;  // on the Scoreboard the next scan is seconds away
    CHECK(owner_live_night(o));
  }

  // Clock: between games only, never over a live game, a final still up or
  // a game about to start.
  p.after = (uint8_t) After::CLOCK;
  {
    WakeState s;
    in.kick = kick;
    at(kick - 3 * 3600);
    wake_step(p, s, in);
    CHECK(wake_clock(p, s, in));
    at(kick - 15 * 60);
    wake_step(p, s, in);
    CHECK(!wake_clock(p, s, in));
    at(kick + 60, true);
    wake_step(p, s, in);
    CHECK(!wake_clock(p, s, in));
    in.kick = kick + 86400;
    at(kick + 3 * 3600);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);
    CHECK(!wake_clock(p, s, in));  // the final is up
    at(kick + 3 * 3600 + 30 * 60);
    CHECK(wake_step(p, s, in) == WakeStep::NONE);  // Clock never turns the panel off
    CHECK(wake_clock(p, s, in));
    CHECK(!s.asleep);
    // No game ahead at all: the clock
    in.kick = 0;
    CHECK(wake_clock(p, s, in));
    in.has_team = false;
    CHECK(!wake_clock(p, s, in));
    in.has_team = true;
    p.after = (uint8_t) After::SCOREBOARD;
    CHECK(!wake_clock(p, s, in));
  }

  // A remote press that follows a team or asks for the Scoreboard ends the
  // clock or Smart board between games; it comes back only after the next
  // game's final.
  for (uint8_t after :
       {(uint8_t) After::CLOCK, (uint8_t) After::SMART, (uint8_t) After::EFFECTS, (uint8_t) After::FLIGHTS}) {
    p.after = after;
    auto page = [&](const WakeState &s) {
      return after == (uint8_t) After::CLOCK     ? wake_clock(p, s, in)
             : after == (uint8_t) After::SMART   ? wake_smart(p, s, in)
             : after == (uint8_t) After::EFFECTS ? wake_effects(p, s, in)
                                                 : wake_flights(p, s, in);
    };
    // Each choice puts up its own page only.
    at(kick - 3 * 3600);
    {
      WakeState s0;
      CHECK_EQ(wake_clock(p, s0, in) + wake_smart(p, s0, in) + wake_effects(p, s0, in) + wake_flights(p, s0, in), 1);
    }
    WakeState s;
    in.kick = kick;
    at(kick - 3 * 3600);
    wake_step(p, s, in);
    CHECK(page(s));
    s.held = true;
    CHECK(!page(s));
    at(kick - 2 * 3600);
    wake_step(p, s, in);
    CHECK(!page(s));  // still held, hours later
    at(kick + 60, true);
    wake_step(p, s, in);
    CHECK(!s.held);  // the next game went live
    in.kick = kick + 86400;
    at(kick + 3 * 3600);
    wake_step(p, s, in);
    CHECK(!page(s));  // its final is up
    at(kick + 3 * 3600 + 30 * 60);
    wake_step(p, s, in);
    CHECK(page(s));  // and after it, the page is back
  }
  p.after = (uint8_t) After::SCOREBOARD;
  in.kick = kick;
  CHECK_EQ(std::string(wake_word(true, false)), std::string("asleep"));
  CHECK_EQ(std::string(wake_word(false, true)), std::string("clock"));
  CHECK_EQ(std::string(wake_word(false, false)), std::string(""));
  CHECK_EQ(std::string(wake_word(false, false, false, true)), std::string("effects"));
  CHECK_EQ(std::string(wake_word(false, false, false, false, true)), std::string("flights"));

  // Effects between games: up only while nothing else needs the screen.
  FxBetween fx;
  fx.between = fx.board_ready = fx.power_on = fx.screen_on = fx.wifi = true;
  CHECK(fx_between_want(fx));
  for (bool FxBetween::*need : {&FxBetween::between, &FxBetween::board_ready, &FxBetween::power_on,
                                &FxBetween::screen_on, &FxBetween::wifi}) {
    FxBetween f = fx;
    f.*need = false;
    CHECK(!fx_between_want(f));
  }
  for (bool FxBetween::*takes : {&FxBetween::trouble, &FxBetween::mark, &FxBetween::banner, &FxBetween::card_turn}) {
    FxBetween f = fx;
    f.*takes = true;
    CHECK(!fx_between_want(f));
  }
  CHECK(!fx_between_want(FxBetween{}));  // nothing known yet: no effect
}

static void test_offseason() {
  const int64_t now = 1792080000;  // any fixed instant
  const int64_t day = 24 * 3600;
  const int64_t football = season_horizon(Sport::FOOTBALL);
  const int64_t hockey = season_horizon(Sport::HOCKEY);
  CHECK_EQ(football, (int64_t) 0);
  CHECK_EQ(hockey, kSeasonHorizon);
  CHECK_EQ(season_horizon(Sport::BASEBALL), kSeasonHorizon);
  // The team endpoint named no game: the clock, whatever the sport.
  CHECK(off_season(GameState::NOT_FOUND, 0, now, football));
  CHECK(off_season(GameState::NOT_FOUND, 0, now, hockey));
  // Football has no horizon: a game 20 days out stays on its card, and so
  // does an old final.
  CHECK(!off_season(GameState::PRE, now + 20 * day, now, football));
  CHECK(!off_season(GameState::POST, now - 60 * day, now, football));
  // An NHL team 11 days out reaches the clock; 9 days, or exactly 10, does not.
  CHECK(off_season(GameState::PRE, now + 11 * day, now, hockey));
  CHECK(!off_season(GameState::PRE, now + 9 * day, now, hockey));
  CHECK(!off_season(GameState::PRE, now + 10 * day, now, hockey));
  // A final older than the horizon is the end of the season.
  CHECK(off_season(GameState::POST, now - 11 * day, now, hockey));
  CHECK(!off_season(GameState::POST, now - 2 * day, now, hockey));
  CHECK(!off_season(GameState::IN, now - 11 * day, now, hockey));

  // Favorites, one favorite at a time: the clock needs every one at 1.
  CHECK_EQ(fav_off_season(false, false, false, GameState::NOT_FOUND, 0, now, hockey), -1);  // not read yet
  CHECK_EQ(fav_off_season(true, false, false, GameState::NOT_FOUND, 0, now, hockey), 1);    // no game named
  // Next season's opener named, as ESPN lists it in November for an MLB
  // team: past the horizon, the same as no game.
  CHECK_EQ(fav_off_season(true, true, true, GameState::PRE, now + 120 * day, now, hockey), 1);
  CHECK_EQ(fav_off_season(true, true, false, GameState::NOT_FOUND, now + 120 * day, now, hockey), 1);  // not polled yet
  CHECK_EQ(fav_off_season(true, true, true, GameState::PRE, now + 2 * day, now, hockey), 0);  // a game this week
  CHECK_EQ(fav_off_season(true, true, true, GameState::POST, now - 2 * day, now, hockey), 0);
  CHECK_EQ(fav_off_season(true, true, true, GameState::POST, now - 40 * day, now, hockey), 1);  // the last final
  CHECK_EQ(fav_off_season(true, true, true, GameState::IN, now - 11 * day, now, hockey), 0);
  // Football keeps its card however far the game is.
  CHECK_EQ(fav_off_season(true, true, true, GameState::PRE, now + 200 * day, now, football), 0);

  // The Next line. Wed Sep 9 2026, 10:00 AM.
  struct tm wed = mk(2026, 251, 3, 10, 0, 8, 9);
  CHECK_EQ(next_line("DAL", "PHI", true, mk(2026, 255, 0, 15, 25, 8, 13), wed),
           std::string("Next: DAL vs PHI Sun 3:25 PM"));
  CHECK_EQ(next_line("DAL", "PHI", true, mk(2026, 251, 3, 19, 0, 8, 9), wed),
           std::string("Next: DAL vs PHI Today 7:00 PM"));
  CHECK_EQ(next_line("BOS", "NYR", false, mk(2026, 252, 4, 0, 5, 8, 10), wed),
           std::string("Next: at NYR Tomorrow 12:05 AM"));
  // Months out, the date: Thu Oct 15 2026 to Fri Mar 26 2027.
  struct tm oct15 = mk(2026, 287, 4, 21, 30, 9, 15);
  struct tm mar26 = mk(2027, 84, 5, 19, 5, 2, 26);
  CHECK_EQ(next_line("COL", "PHI", false, mar26, oct15), std::string("Next: at PHI Mar 26 7:05 PM"));
  // The board puts the kickoff on its own line.
  CHECK_EQ(next_line("COL", "PHI", false, mar26, oct15, "\n"), std::string("Next: at PHI\nMar 26 7:05 PM"));
  CHECK_EQ(next_line("COL", "LAD", true, mar26, oct15, "\n"), std::string("Next: COL vs LAD\nMar 26 7:05 PM"));
  // An opponent ESPN has not named yet.
  CHECK_EQ(next_line("COL", "", true, mar26, oct15), std::string("Next game Mar 26 7:05 PM"));
  // A game with no time yet shows TBD, not ESPN's midnight placeholder.
  CHECK_EQ(next_line("COL", "PHI", false, mar26, oct15, " ", true), std::string("Next: at PHI Mar 26 TBD"));
  CHECK_EQ(next_line("COL", "PHI", false, mar26, oct15, "\n", true), std::string("Next: at PHI\nMar 26 TBD"));
  // A neutral site (a bowl, a tournament) says "vs", home or away.
  CHECK_EQ(next_line("ASU", "SMU", false, mar26, oct15, " ", false, true),
           std::string("Next: ASU vs SMU Mar 26 7:05 PM"));
  CHECK_EQ(next_line("ASU", "SMU", true, mar26, oct15, "\n", false, true),
           std::string("Next: ASU vs SMU\nMar 26 7:05 PM"));
  CHECK_EQ(next_line("", "SMU", false, mar26, oct15, " ", true, true), std::string("Next: vs SMU Mar 26 TBD"));
  CHECK_EQ(next_line("COL", "PHI", false, mar26, oct15, " ", false, false), std::string("Next: at PHI Mar 26 7:05 PM"));

  // The clock itself: 12-hour, no seconds, no leading zero.
  CHECK_EQ(clock_time_text(mk(2026, 287, 4, 0, 5, 9, 15)), std::string("12:05 AM"));
  CHECK_EQ(clock_time_text(mk(2026, 287, 4, 9, 7, 9, 15)), std::string("9:07 AM"));
  CHECK_EQ(clock_time_text(mk(2026, 287, 4, 12, 0, 9, 15)), std::string("12:00 PM"));
  CHECK_EQ(clock_time_text(oct15), std::string("9:30 PM"));
  CHECK_EQ(clock_date_text(oct15), std::string("Thu, Oct 15"));
  CHECK_EQ(clock_date_text(mar26), std::string("Fri, Mar 26"));

  // Team colors, lifted when dark; neutral gray with no team.
  CHECK_EQ(clock_color(false, 0xE31837), kClockNeutral);
  CHECK_EQ(clock_color(false, 0xFFFFFF), kClockNeutral);
  CHECK_EQ(clock_color(true, 0xE31837), (uint32_t) 0xE31837);
  CHECK_EQ(clock_color(true, 0x002A5C), (uint32_t) 0x0057C0);
  CHECK_EQ(clock_color(true, 0x000000), (uint32_t) 0xFFFFFF);
  CHECK_EQ(clock_color(true, parse_color("")), (uint32_t) 0xFFFFFF);  // a team with no color from ESPN
}

// Reads text through MsgReader in pieces of `step` bytes, as a socket hands it over.
static MsgReader<std::string> read_list(const std::string &file, uint32_t from, uint32_t max, size_t step) {
  MsgReader<std::string> r(from, max);
  bool more = true;
  for (size_t i = 0; i < file.size() && more; i += step)
    more = r.feed(file.data() + i, std::min(step, file.size() - i));
  if (more)
    r.finish();
  return r;
}

static struct tm utc_tm(int64_t epoch) {
  time_t t = (time_t) epoch;
  return *gmtime(&t);
}

// The schedule and season recap cards (season.h): one read of the season
// schedule, its next games, the regular season's record and how the
// playoffs ended.
static void test_season() {
  // In season (Dallas, week 9): ten games ahead, soonest first, and the
  // record so far counted from the finals.
  SeasonRead r;
  CHECK(parse_season_str(slurp("fixtures/schedule_nfl_dal_inseason.json"), 6, r));
  CHECK_EQ(r.year, 2026);
  CHECK_EQ(season_record(r, Sport::FOOTBALL, ""), std::string("3-4"));
  CHECK(!r.post);
  CHECK_EQ(r.next.size(), kSeasonGames);
  CHECK_EQ(r.next[0].opp, std::string("ARI"));
  CHECK(r.next[0].home);
  CHECK_EQ(r.next[0].tv, std::string("Fox"));
  CHECK_EQ(r.next[0].kickoff_epoch, parse_iso8601_z("2026-11-01T18:00Z"));
  CHECK_EQ(r.next[1].opp, std::string("IND"));
  CHECK(!r.next[1].home);
  CHECK(!r.next[0].neutral);
  CHECK(!r.next[1].neutral);
  // A neutral site: Baltimore and Dallas, 9/27, with ESPN listing Dallas at
  // home. Both schedules say "vs".
  SeasonRead dal, bal;
  CHECK(parse_season_str(slurp("fixtures/schedule_nfl_dal.json"), 6, dal));
  CHECK(parse_season_str(slurp("fixtures/schedule_nfl_dal.json"), 33, bal));
  const int64_t dublin = parse_iso8601_z("2026-09-27T20:25Z");
  int seen = 0;
  for (const SeasonGame &g : dal.next) {
    if (g.kickoff_epoch == dublin) {
      seen++;
      CHECK(g.home && g.neutral);
    } else if (g.opp == "NYG") {
      seen++;
      CHECK(!g.home && !g.neutral);
      CHECK(schedule_line(utc_tm(g.kickoff_epoch), g, true).find(" @ NYG ") != std::string::npos);
    }
  }
  CHECK_EQ(seen, 2);
  CHECK_EQ(bal.next.size(), (size_t) 1);
  if (bal.next.size() == 1) {
    CHECK_EQ(bal.next[0].opp, std::string("DAL"));
    CHECK(!bal.next[0].home);
    CHECK(bal.next[0].neutral);
    CHECK(schedule_line(utc_tm(bal.next[0].kickoff_epoch), bal.next[0], true).find(" vs DAL ") != std::string::npos);
    CHECK(schedule_line(utc_tm(bal.next[0].kickoff_epoch), bal.next[0], false).find("@") == std::string::npos);
  }
  // Three to show; one played drops off and the spare comes in.
  CHECK_EQ(season_upcoming(r, r.next[0].kickoff_epoch - 1).size(), kSeasonShown);
  std::vector<SeasonGame> up = season_upcoming(r, r.next[0].kickoff_epoch);
  CHECK_EQ(up.size(), kSeasonShown);
  CHECK_EQ(up[0].opp, std::string("IND"));
  CHECK(season_upcoming(r, r.next[3].kickoff_epoch).empty());

  // Off season, playoffs lost (Dallas Wings): the 44-game regular season
  // and the first round's last game.
  CHECK(parse_season_str(slurp("fixtures/schedule_wnba_dal_offseason.json"), 3, r));
  CHECK_EQ(r.year, 2026);
  CHECK_EQ(season_record(r, Sport::FOOTBALL, "1-2"), std::string("27-17"));
  CHECK(r.post && !r.post_won);
  CHECK_EQ(std::string(r.round), std::string("First Round"));
  CHECK(r.next.empty());
  CHECK(season_recap_ready(r, ""));
  CHECK_EQ(recap_header("DAL", r.year), std::string("DAL 2026"));
  CHECK_EQ(recap_body(r, Sport::BASKETBALL, ""), std::string("27-17\nlost First Round"));

  // A schedule of the playoffs alone (Yankees, October): the record is the
  // team read's.
  CHECK(parse_season_str(slurp("fixtures/schedule_mlb_nyy_offseason.json"), 10, r));
  CHECK_EQ(r.finals(), 0);
  CHECK(r.post && !r.post_won);
  CHECK_EQ(std::string(r.round), std::string("ALDS"));
  CHECK_EQ(recap_body(r, Sport::BASKETBALL, "93-68"), std::string("93-68\nlost ALDS"));
  CHECK(season_recap_ready(r, "93-68"));
  CHECK(!season_recap_ready(r, ""));
  // A team that missed the playoffs, read while the list holds only the
  // playoffs: no finals of its own and no playoff game, the record alone.
  SeasonRead missed;
  missed.year = 2025;
  CHECK(season_recap_ready(missed, "7-10"));
  CHECK_EQ(recap_body(missed, Sport::FOOTBALL, "7-10"), std::string("7-10"));
  CHECK(!season_recap_ready(missed, ""));
  CHECK_EQ(recap_body(r, Sport::BASKETBALL, ""), std::string("lost ALDS"));

  // Soccer: results newest first, a draw neither side won, written W-D-L;
  // the playoff round from the season type's name.
  CHECK(parse_season_str(slurp("fixtures/schedule_mls_cin_2025.json"), 18267, r));
  CHECK_EQ(r.year, 2025);
  CHECK_EQ(season_record(r, Sport::SOCCER, ""), std::string("20-5-9"));
  CHECK(r.post && !r.post_won);
  CHECK_EQ(std::string(r.round), std::string("East Semifinals"));
  CHECK_EQ(recap_body(r, Sport::SOCCER, ""), std::string("20-5-9\nlost East Semifinals"));

  // College: the playoff's sponsor and bowl left off.
  CHECK(parse_season_str(slurp("fixtures/schedule_ncaa_ala_2025_post.json"), 333, r));
  CHECK_EQ(r.year, 2025);
  CHECK_EQ(std::string(r.round), std::string("CFP Quarterfinal"));
  CHECK(!r.post_won);
  // NBA: the series, not the game.
  CHECK(parse_season_str(slurp("fixtures/schedule_nba_phi_2026_post.json"), 20, r));
  CHECK_EQ(std::string(r.round), std::string("East Semifinals"));
  // NBA in season (Mavericks, 11/3): an 82-game list, seven played (4-3),
  // an NBA Cup game counted like any other.
  CHECK(parse_season_str(slurp("fixtures/schedule_nba_dal_inseason.json"), 6, r));
  CHECK_EQ(r.year, 2027);
  CHECK_EQ(season_record(r, Sport::BASKETBALL, ""), std::string("4-3"));
  CHECK_EQ(r.next.size(), kSeasonGames);
  CHECK_EQ(r.next[0].opp, std::string("SA"));
  CHECK(!r.next[0].home);
  CHECK_EQ(r.next[0].tv, std::string("ESPN"));
  CHECK_EQ(r.next[0].kickoff_epoch, parse_iso8601_z("2026-11-05T02:30Z"));
  CHECK_EQ(r.next[2].tv, std::string("DAZN (YES)"));
  // Hockey: an overtime or shootout loss is the record's third number,
  // written even when it's 0 (Ducks: 15 overtime and 8 shootout finals in
  // 2025-26, 6 of them lost).
  CHECK(parse_season_str(slurp("fixtures/schedule_nhl_ana_2026.json"), 25, r));
  CHECK_EQ(r.year, 2026);
  CHECK(r.wins == 43 && r.losses == 39 && r.late_losses == 6 && r.ties == 0);
  CHECK_EQ(season_record(r, Sport::HOCKEY, ""), std::string("43-33-6"));
  CHECK_EQ(recap_body(r, Sport::HOCKEY, ""), std::string("43-33-6"));
  CHECK(parse_season_str(slurp("fixtures/schedule_nhl_ana_inseason.json"), 25, r));
  CHECK_EQ(season_record(r, Sport::HOCKEY, ""), std::string("6-7-1"));
  CHECK_EQ(r.next[0].opp, std::string("VAN"));
  CHECK_EQ(r.next[3].opp, std::string("PIT"));
  CHECK(r.next[3].home);
  SeasonRead no_ot;
  no_ot.wins = 5;
  no_ot.losses = 2;
  CHECK_EQ(season_record(no_ot, Sport::HOCKEY, ""), std::string("5-2-0"));
  // A basketball overtime loss is a plain loss.
  no_ot.late_losses = 1;
  CHECK_EQ(season_record(no_ot, Sport::BASKETBALL, ""), std::string("5-2"));
  // College basketball's tournament: the round, not the region.
  CHECK(parse_season_str(slurp("fixtures/schedule_mcbb_ala_2026_post.json"), 333, r));
  CHECK(r.post && !r.post_won);
  CHECK_EQ(std::string(r.round), std::string("NCAA Sweet 16"));
  CHECK_EQ(recap_body(r, Sport::BASKETBALL, "23-10"), std::string("23-10\nlost NCAA Sweet 16"));
  // The women's (South Carolina, lost the 2026 title game).
  CHECK(parse_season_str(slurp("fixtures/schedule_wcbb_sc_2026_post.json"), 2579, r));
  CHECK_EQ(recap_body(r, Sport::BASKETBALL, "31-3"), std::string("31-3\nlost NCAA National Championship"));

  CHECK_EQ(season_url(League::NFL, 6, true), schedule_url(League::NFL, 6));
  CHECK_EQ(season_url(League::MLS, 18267, false), schedule_url(League::MLS, 18267));
  CHECK_EQ(season_url(League::MLS, 18267, true),
           std::string("https://site.api.espn.com/apis/site/v2/sports/soccer/usa.1/teams/18267/schedule"));

  // A bowl team (Virginia, 12/12/2026): the regular season's list ends at
  // its last game, 7-5 with nothing ahead, so the postseason's list is read
  // too. It holds the Pinstripe Bowl, Sat 12/26 at noon Eastern against
  // Northwestern on ABC, at Yankee Stadium: a neutral site with ESPN
  // calling Virginia the away side, so the card says "vs".
  CHECK_EQ(season_post_url(League::NCAA, 258),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/college-football/teams/258/schedule?seasontype=3"));
  SeasonRead uva, bowl;
  CHECK(parse_season_str(slurp("fixtures/schedule_ncaa_uva_2026.json"), 258, uva));
  CHECK_EQ(uva.year, 2026);
  CHECK_EQ(uva.type, 2);
  CHECK_EQ(season_record(uva, Sport::FOOTBALL, ""), std::string("7-5"));
  CHECK(uva.next.empty() && !uva.post);
  CHECK(season_wants_post(uva, Sport::FOOTBALL, false));
  CHECK(!season_wants_post(uva, Sport::FOOTBALL, true));  // between seasons: the recap reads only its own list
  CHECK(!season_wants_post(uva, Sport::SOCCER, false));
  CHECK(parse_season_str(slurp("fixtures/schedule_ncaa_uva_2026_post.json"), 258, bowl));
  CHECK_EQ(bowl.type, 3);
  CHECK(!season_wants_post(bowl, Sport::FOOTBALL, false));  // already the postseason's list
  season_take_post(uva, bowl);
  CHECK_EQ(season_record(uva, Sport::FOOTBALL, ""), std::string("7-5"));
  CHECK_EQ(uva.year, 2026);
  CHECK_EQ(uva.next.size(), (size_t) 1);
  const int64_t pinstripe = 1798304400;  // 2026-12-26 17:00 UTC: 20813 days of 86400 s, plus 17 h
  const int64_t dec12 = 1797094800;      // 2026-12-12 17:00 UTC, two weeks before
  if (uva.next.size() == 1) {
    const SeasonGame &g = uva.next[0];
    CHECK_EQ(g.kickoff_epoch, pinstripe);
    CHECK_EQ(g.opp, std::string("NU"));
    CHECK(!g.home && g.neutral && !g.time_tbd);
    CHECK_EQ(g.tv, std::string("ABC"));
    const std::vector<SeasonGame> up = season_upcoming(uva, dec12);
    CHECK_EQ(up.size(), (size_t) 1);
    CHECK(season_card(false, true, true, !up.empty(), true) == SeasonCard::SCHEDULE);
    const struct tm eastern = utc_tm(pinstripe - 5 * 3600);  // EST
    CHECK_EQ(schedule_line(eastern, g, true), std::string("Sat 12/26 vs NU 12P ABC"));
    CHECK_EQ(schedule_line(eastern, g, false), std::string("Sat 12/26\nNU 12P"));
    CHECK(season_upcoming(uva, pinstripe).empty());  // kicked off
  }
  // A CFP first round on a campus (Indiana at BYU, Fri 12/18 8 PM Eastern):
  // not a neutral site, so "@".
  SeasonRead iu;
  CHECK(parse_season_str(slurp("fixtures/schedule_ncaa_ind_2026_post.json"), 84, iu));
  CHECK_EQ(iu.next.size(), (size_t) 1);
  if (iu.next.size() == 1) {
    const SeasonGame &g = iu.next[0];
    CHECK(!g.home && !g.neutral);
    CHECK_EQ(g.kickoff_epoch, (int64_t) 1797642000);  // 2026-12-19 01:00 UTC
    CHECK_EQ(schedule_line(utc_tm(g.kickoff_epoch - 5 * 3600), g, true), std::string("Fri 12/18 @ BYU 8P ESPN"));
  }
  // A team with no bowl (Boston College, 5-7): ESPN's postseason list is
  // empty and names no season. It parses, and there's still nothing ahead.
  SeasonRead bc;
  CHECK(parse_season_str(slurp("fixtures/schedule_ncaa_bc_2026_post.json"), 103, bc));
  CHECK(bc.next.empty() && bc.type == 0 && !bc.post);
  SeasonRead bc_reg = uva;
  bc_reg.next.clear();
  season_take_post(bc_reg, bc);
  CHECK(bc_reg.next.empty());
  CHECK_EQ(season_record(bc_reg, Sport::FOOTBALL, ""), std::string("7-5"));
  CHECK(season_card(false, true, true, false, true) == SeasonCard::NONE);

  // Not JSON, or a team not in it.
  CHECK(!parse_season_str("<html>", 6, r));
  CHECK(parse_season_str(slurp("fixtures/schedule_nfl_dal_inseason.json"), 99999, r));
  CHECK(r.next.empty() && r.finals() == 0);
  CHECK(!season_recap_ready(r, ""));
  // A team that missed the playoffs, read while they're on (Rockies, 10/31):
  // the season's year and an empty list; the record is the team read's.
  CHECK(parse_season_str(slurp("fixtures/schedule_mlb_col_missed.json"), 27, r));
  CHECK(r.year == 2026 && r.finals() == 0 && !r.post && r.next.empty());
  CHECK(season_recap_ready(r, "58-104"));
  CHECK_EQ(recap_body(r, Sport::BASKETBALL, "58-104"), std::string("58-104"));

  CHECK_EQ(season_round("NFC Wild Card Playoffs", "Postseason"), std::string("NFC Wild Card"));
  CHECK_EQ(season_round("Super Bowl LX", "Postseason"), std::string("Super Bowl LX"));
  CHECK_EQ(season_round("World Series - Game 7", "Postseason"), std::string("World Series"));
  CHECK_EQ(season_round("", "Postseason"), std::string(""));
  CHECK_EQ(season_round("", "Western Conference Playoffs - Round One"), std::string("West Round One"));
  CHECK_EQ(season_round("Duke's Mayo Bowl Presented by Duke's", "Postseason"), std::string("Duke's Mayo Bowl"));
  // ESPN's 2026 bowl and playoff headlines. A bowl behind a long sponsor goes
  // by its own name; a playoff game at a bowl by its round.
  CHECK_EQ(season_round("Union Home Mortgage Gasparilla Bowl", "Postseason"), std::string("Gasparilla Bowl"));
  CHECK_EQ(season_round("Liberty Mutual Music City Bowl", "Postseason"), std::string("Music City Bowl"));
  CHECK_EQ(season_round("San Diego County Credit Union Poinsettia Bowl", "Postseason"),
           std::string("Poinsettia Bowl"));
  CHECK_EQ(season_round("IS4S Salute to Veterans Bowl", "Postseason"), std::string("IS4S Salute to Veterans Bowl"));
  CHECK_EQ(season_round("College Football Playoff First Round Game", "Postseason"),
           std::string("CFP First Round Game"));
  CHECK_EQ(season_round("College Football Playoff Quarterfinal at the Goodyear Cotton Bowl Classic", "Postseason"),
           std::string("CFP Quarterfinal"));
  CHECK_EQ(season_round("College Football Playoff Quarterfinal at the Rose Bowl Presented by Prudential", "Postseason"),
           std::string("CFP Quarterfinal"));
  CHECK_EQ(season_round("College Football Playoff Semifinal at the Allstate Sugar Bowl", "Postseason"),
           std::string("CFP Semifinal"));
  CHECK_EQ(season_round("College Football Playoff National Championship Presented by AT&T", "Postseason"),
           std::string("CFP National Championship"));
  CHECK(season_round(std::string(60, 'x') + " y", "").size() <= kSeasonRoundMax);
  CHECK_EQ(season_round("NCAA Men's Basketball Championship - West Region - First Four", "Postseason"),
           std::string("NCAA First Four"));
  CHECK_EQ(season_round("NCAA Men's Basketball Championship - Final Four", "Postseason"),
           std::string("NCAA Final Four"));
  CHECK_EQ(season_round("NCAA Men's Basketball Championship - National Championship", "Postseason"),
           std::string("NCAA National Championship"));
  CHECK_EQ(season_round("NCAA Women's Basketball Championship - Regional 4 in Sacramento - Sweet 16", "Postseason"),
           std::string("NCAA Sweet 16"));
  CHECK_EQ(season_round("NCAA Women's Basketball Championship - Final Four", "Postseason"),
           std::string("NCAA Final Four"));
  CHECK_EQ(season_round("NIT - Quarterfinal", "Postseason"), std::string("NIT Quarterfinal"));
  CHECK_EQ(season_round("College Basketball Crown - Semifinals", "Postseason"), std::string("Crown Semifinals"));
  CHECK_EQ(season_round("West 2nd Round - Game 6", "Postseason"), std::string("West 2nd Round"));
  SeasonRead w;
  w.year = 2025;
  w.wins = 15;
  w.losses = 2;
  w.post = w.post_won = true;
  w.set_round("Super Bowl LX");
  CHECK_EQ(recap_body(w, Sport::FOOTBALL, ""), std::string("15-2\nwon Super Bowl LX"));
  w.ties = 1;
  w.set_round("");
  CHECK_EQ(recap_body(w, Sport::FOOTBALL, ""), std::string("15-2-1\nwon in the playoffs"));

  // The card's lines: wide on two panels, two lines a game on one.
  struct tm kick {};
  kick.tm_wday = 0;
  kick.tm_mon = 10;
  kick.tm_mday = 1;
  kick.tm_hour = 12;
  SeasonGame g;
  g.home = true;
  g.opp = "ARI";
  g.tv = "Fox";
  CHECK_EQ(schedule_line(kick, g, true), std::string("Sun 11/1 vs ARI 12P Fox"));
  CHECK_EQ(schedule_line(kick, g, false), std::string("Sun 11/1\nARI 12P"));
  g.home = false;
  g.opp = "UCLA";
  kick.tm_hour = 19;
  kick.tm_min = 30;
  CHECK_EQ(schedule_line(kick, g, false), std::string("Sun 11/1\n@UCLA 7:30P"));
  g.tv = "ESPN Unlimited";
  CHECK_EQ(schedule_line(kick, g, true), std::string("Sun 11/1 @ UCLA 7:30P"));
  // A neutral site reads like home, whichever side ESPN lists.
  g.neutral = true;
  CHECK_EQ(schedule_line(kick, g, true), std::string("Sun 11/1 vs UCLA 7:30P"));
  CHECK_EQ(schedule_line(kick, g, false), std::string("Sun 11/1\nUCLA 7:30P"));
  g.neutral = false;
  g.time_tbd = true;
  kick.tm_hour = 0;
  CHECK_EQ(schedule_line(kick, g, false), std::string("Sun 11/1\n@UCLA TBD"));
  CHECK_EQ(season_time(kick, false), std::string("12:30A"));
  kick.tm_min = 0;
  CHECK_EQ(season_time(kick, false), std::string("12A"));
  for (const char *line : {"Sun 11/1", "@UCLA 12:30P"})
    CHECK(std::string(line).size() <= 12);
  // The longest real wide line, a four-letter opponent at 12:30 on a
  // two-digit date, still fits 25 characters; the network is left off.
  struct tm late {};
  late.tm_wday = 3;
  late.tm_mon = 11;
  late.tm_mday = 30;
  late.tm_hour = 12;
  late.tm_min = 30;
  SeasonGame lg;
  lg.home = true;
  lg.opp = "UCLA";
  lg.tv = "ESPN";
  CHECK_EQ(schedule_line(late, lg, true), std::string("Wed 12/30 vs UCLA 12:30P"));
  CHECK(schedule_line(late, lg, true).size() <= 25);
  CHECK_EQ(schedule_header("DAL"), std::string("DAL SCHEDULE"));

  // Which card a team's turn shows.
  CHECK(season_card(false, true, true, true, true) == SeasonCard::SCHEDULE);
  CHECK(season_card(false, false, true, true, true) == SeasonCard::NONE);
  CHECK(season_card(false, true, true, false, true) == SeasonCard::NONE);
  CHECK(season_card(true, true, true, true, true) == SeasonCard::RECAP);
  CHECK(season_card(true, true, false, true, true) == SeasonCard::NONE);
  CHECK(season_card(true, true, true, true, false) == SeasonCard::NONE);

  // Read every six hours, for the other half of the season kSeasonRetryMs
  // after the last read, not again for kSeasonRetryMs after a failure.
  const uint32_t t = 100000000;
  CHECK(season_read_due(t, 0, 0, true, false));
  CHECK(!season_read_due(t, t - 1000, 0, true, false));
  CHECK(season_read_due(t, t - kSeasonReadMs, 0, true, false));
  CHECK(!season_read_due(t, t - 1000, 0, false, false));
  CHECK(season_read_due(t, t - kSeasonRetryMs, 0, false, false));
  CHECK(!season_read_due(t, 0, t - 1000, true, false));
  CHECK(season_read_due(t, 0, t - kSeasonRetryMs, true, false));
  // A big schedule: once a day, an hour after a failure or a turn of the season.
  CHECK(season_read_due(t, 0, 0, true, true));
  CHECK(!season_read_due(t, t - kSeasonReadMs, 0, true, true));
  CHECK(!season_read_due(t, t - kSeasonBigReadMs + 1000, 0, true, true));
  CHECK(season_read_due(t, t - kSeasonBigReadMs, 0, true, true));
  CHECK(!season_read_due(t, t - kSeasonRetryMs, 0, false, true));
  CHECK(season_read_due(t, t - kSeasonBigRetryMs, 0, false, true));
  CHECK(!season_read_due(t, 0, t - kSeasonRetryMs, true, true));
  CHECK(season_read_due(t, 0, t - kSeasonBigRetryMs, true, true));

  // Which leagues have the cards, and which read once a day. Golf has no
  // season schedule to recap, MLB's is too big to read, and college
  // baseball's and softball's stop at the regionals.
  for (const auto &l : kLeagues) {
    CHECK_EQ(season_cards(l), l.sport != Sport::BASEBALL && !golf_league(l.league));
    CHECK_EQ(season_big(l), !l.season_list);
  }
  CHECK(season_big(*league_info(League::NHL)) && season_cards(*league_info(League::NHL)));
  CHECK(!season_big(*league_info(League::EPL)));
}

// The news card (news.h): the feed, its headlines, the source in turn and the
// hourly read.
static void test_news() {
  CHECK_EQ(news_url(League::NFL, 0), std::string("https://site.api.espn.com/apis/site/v2/sports/football/nfl/news?limit=6"));
  CHECK_EQ(news_url(League::NCAA, 251),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/college-football/news?limit=6&team=251"));
  // The recorded feed: six headlines in ESPN's order, one per line.
  std::string list;
  CHECK_EQ(parse_news_str(slurp("fixtures/news_nfl.json"), list), 6);
  CHECK_EQ(msg_count(list), 6u);
  CHECK_EQ(msg_entries(list, 0, 1), std::string("Cardinals' Budda Baker hopes to stay with Arizona at trade deadline"));
  CHECK_EQ(msg_entries(list, 5, 1),
           std::string("Justin Jefferson on down year amid Vikes' 6-0 start: 'What we're doing is working'"));
  // Cleaned like a message entry: one line, no emoji, cut at kNewsLineMax;
  // an empty headline is skipped, and no more than kNewsMax are kept.
  std::string json = "{\"articles\":[{\"headline\":\"  Two\\nlines \xF0\x9F\x8F\x88 here \"},{\"headline\":\"\"},"
                     "{\"type\":\"Media\"},{\"headline\":\"" + std::string(200, 'x') + "\"}";
  for (int i = 0; i < 8; i++)
    json += ",{\"headline\":\"h" + std::to_string(i) + "\"}";
  json += "]}";
  CHECK_EQ(parse_news_str(json, list), 6);
  CHECK_EQ(msg_entries(list, 0, 1), std::string("Two lines here"));
  CHECK_EQ(msg_entries(list, 1, 1).size(), kNewsLineMax);
  CHECK_EQ(msg_entries(list, 5, 1), std::string("h3"));
  // No articles list, or not JSON: a failed read that leaves the list as it was.
  list = "kept";
  CHECK_EQ(parse_news_str("{\"header\":\"NFL News\"}", list), -1);
  CHECK_EQ(parse_news_str("<html>", list), -1);
  CHECK_EQ(list, std::string("kept"));
  CHECK_EQ(parse_news_str("{\"articles\":[]}", list), 0);
  CHECK(list.empty());

  CHECK_EQ(news_header("DAL", "NFL"), std::string("DAL NEWS"));
  CHECK_EQ(news_header("", "NCAAF"), std::string("NCAAF NEWS"));
  CHECK_EQ(news_header(nullptr, "MLB"), std::string("MLB NEWS"));

  // One source per read, in turn.
  std::vector<NewsSource> c = {{League::NFL, 6}, {League::MLB, 0}, {League::NCAA, 251}};
  NewsSource s;
  CHECK(news_source(c, 0, s) && s == (NewsSource{League::NFL, 6}));
  CHECK(news_source(c, 1, s) && s == (NewsSource{League::MLB, 0}));
  CHECK(news_source(c, 5, s) && s == (NewsSource{League::NCAA, 251}));
  CHECK(news_source(c, 6, s) && s == (NewsSource{League::NFL, 6}));
  CHECK(!news_source({}, 0, s));

  // Read once an hour, sooner when the panel stopped following the source,
  // and not again for kNewsRetryMs after a failure.
  const uint32_t t = 5000000;
  CHECK(news_read_due(t, 0, true, 0));
  CHECK(!news_read_due(t, t - 1000, true, 0));
  CHECK(!news_read_due(t, t - kNewsReadMs + 1, true, 0));
  CHECK(news_read_due(t, t - kNewsReadMs, true, 0));
  CHECK(news_read_due(t, t - 1000, false, 0));
  CHECK(!news_read_due(t, 0, true, t - 1000));
  CHECK(!news_read_due(t, t - kNewsReadMs, true, t - kNewsRetryMs + 1));
  CHECK(news_read_due(t, t - kNewsReadMs, true, t - kNewsRetryMs));
  // Wraps with millis().
  CHECK(!news_read_due(1000, 0xFFFFFF00u, true, 0));
  CHECK(news_showable(3, true));
  CHECK(!news_showable(3, false));
  CHECK(!news_showable(0, true));
  // The card's clock is the message card's, every kNewsEveryMin.
  CHECK(msg_turn(true, true, false, (uint32_t) kNewsEveryMin * 60000u, kNewsEveryMin, kMsgPageMs) == MsgTurn::SHOW);
  CHECK(msg_turn(true, true, false, (uint32_t) kNewsEveryMin * 60000u - 1, kNewsEveryMin, kMsgPageMs) ==
        MsgTurn::NONE);
  CHECK(msg_turn(true, true, true, kMsgPageMs, kNewsEveryMin, kMsgPageMs) == MsgTurn::HIDE);
}

// The weather card (weather.h): the town's lookup, the forecast, the words
// and icons, and when the card has a turn.
static void test_weather() {
  // A US ZIP asks for the US only ("75019" alone is Paris); anything else
  // travels percent-encoded.
  CHECK(town_is_us_zip("75019"));
  CHECK(!town_is_us_zip("7501"));
  CHECK(!town_is_us_zip("7501a"));
  CHECK_EQ(geocode_url("75019"),
           std::string("https://geocoding-api.open-meteo.com/v1/search?name=75019&count=1&language=en&format=json"
                       "&countryCode=US"));
  CHECK_EQ(geocode_url("St. Mary's, Ga"),
           std::string("https://geocoding-api.open-meteo.com/v1/search?name=St.%20Mary%27s%2C%20Ga&count=1&language=en"
                       "&format=json"));
  CHECK_EQ(url_encode("S\xC3\xA3o"), std::string("S%C3%A3o"));
  CHECK_EQ(forecast_url(32.95457f, -97.01501f, "America/Chicago"),
           std::string("https://api.open-meteo.com/v1/forecast?latitude=32.9546&longitude=-97.0150"
                       "&current=temperature_2m,weather_code,is_day,apparent_temperature,relative_humidity_2m,"
                       "wind_speed_10m,uv_index,wind_gusts_10m,dew_point_2m,visibility,cloud_cover,pressure_msl,snowfall,"
                       "snow_depth&daily=weather_code,temperature_2m_max,"
                       "temperature_2m_min,sunrise,sunset,rain_sum,showers_sum&hourly=temperature_2m,weather_code,"
                       "precipitation_probability,is_day&temperature_unit=fahrenheit&timezone=America%2FChicago"
                       "&forecast_days=4&forecast_hours=15"));
  // The town as kept: one line, no emoji, at most kTownMax bytes.
  CHECK_EQ(town_clean("  Coppell\n\xF0\x9F\x8F\x88 "), std::string("Coppell"));
  CHECK_EQ(town_clean(std::string(60, 'x')).size(), kTownMax);

  // The recorded lookups: the state in the US, the country elsewhere.
  WxPlace p;
  std::string json = slurp("fixtures/wx_geocode_75019.json");
  CHECK(parse_geocode(json, p));
  CHECK(p.valid);
  CHECK_EQ(p.name, std::string("Coppell, Texas"));
  CHECK(std::fabs(p.lat - 32.95457f) < 0.0001f && std::fabs(p.lon + 97.01501f) < 0.0001f);
  json = slurp("fixtures/wx_geocode_paris.json");
  CHECK(parse_geocode(json, p));
  CHECK_EQ(p.name, std::string("Paris, France"));
  // Open-Meteo answered and knows no such place: valid, with no name.
  json = slurp("fixtures/wx_geocode_none.json");
  CHECK(parse_geocode(json, p));
  CHECK(p.valid && p.name.empty());
  // A result without coordinates, or out of range, is no place either.
  json = "{\"results\":[{\"name\":\"Nowhere\",\"latitude\":95,\"longitude\":0}]}";
  CHECK(parse_geocode(json, p) && p.name.empty());
  json = "{\"results\":[{\"name\":\"Nowhere\"}]}";
  CHECK(parse_geocode(json, p) && p.name.empty());
  // Not the geocoder's document: a failed read.
  json = "<html>";
  CHECK(!parse_geocode(json, p));
  // A lookup cut off halfway through a 200 answer fails like that, and keeps
  // 0, no answer: the card says nothing yet instead of "Town not found",
  // and the device page says it couldn't reach Open-Meteo. Only an answer
  // that parsed and named no place is not found.
  json = slurp("fixtures/wx_geocode_75019.json");
  json.resize(json.size() / 2);
  CHECK(!parse_geocode(json, p));
  CHECK_EQ(wx_failed_status(200), 0);
  CHECK_EQ(wx_card_text(true, "75019", wx_failed_status(200) == 200, false), std::string(""));
  CHECK_EQ(wx_card_text(true, "Nowhereville", true, false), std::string("Town not found"));
  CHECK_EQ(wx_failed_status(503), 503);  // an error answer keeps its status
  CHECK_EQ(wx_failed_status(429), 429);
  CHECK_EQ(wx_failed_status(0), 0);      // no answer at all
  CHECK_EQ(place_text(std::string(50, 'y'), "", "Chile", "CL").size(), kPlaceMax);
  // Where the panel is, from its internet address (where_url): the town as
  // kept, the place as the geocoder would name it, its coordinates.
  CHECK_EQ(std::string(where_url()), std::string("https://free.freeipapi.com/api/v1/json"));
  // Guessed at boot only for a panel with no town that nobody set: never saved, or a guess not yet said yes to.
  CHECK(town_guess_at_boot(false, false, 0));
  CHECK(town_guess_at_boot(true, false, 1));
  CHECK(!town_guess_at_boot(true, false, 0));  // cleared on a firmware that kept no source
  CHECK(!town_guess_at_boot(true, false, 2));
  CHECK(!town_guess_at_boot(true, true, 0));
  CHECK(!town_guess_at_boot(true, true, 1));
  json = slurp("fixtures/wx_where.json");
  CHECK(parse_where(json, p));
  CHECK(p.valid);
  CHECK_EQ(p.town, std::string("Coppell"));
  CHECK_EQ(p.name, std::string("Coppell, Texas"));
  CHECK_EQ(p.country, std::string("US"));
  CHECK(std::fabs(p.lat - 32.9546f) < 0.0001f && std::fabs(p.lon + 97.015f) < 0.0001f);
  json = "{\"cityName\":\"Lyon\",\"regionName\":\"Auvergne-Rhone-Alpes\",\"countryName\":\"France\","
         "\"countryCode\":\"FR\",\"latitude\":45.75,\"longitude\":4.85}";
  CHECK(parse_where(json, p) && p.name == "Lyon, France" && p.town == "Lyon");
  // An address it can't place (no town, or 0,0): valid, with no name.
  json = "{\"cityName\":\"\",\"countryCode\":\"\",\"latitude\":0,\"longitude\":0}";
  CHECK(parse_where(json, p) && p.valid && p.name.empty() && p.town.empty());
  json = "{\"cityName\":\"Somewhere\",\"latitude\":0,\"longitude\":0}";
  CHECK(parse_where(json, p) && p.name.empty());
  // Not its document: a failed read.
  json = "{\"error\":\"rate limited\"}";
  CHECK(!parse_where(json, p));
  json = "<html>";
  CHECK(!parse_where(json, p));
  // The firmware's entry points read through a ByteSource.
  struct StringSource : ByteSource {
    explicit StringSource(const std::string &s) : s(s) {}
    size_t next_block(char *dst, size_t n) override {
      size_t take = std::min(n, s.size() - pos);
      memcpy(dst, s.data() + pos, take);
      pos += take;
      return take;
    }
    const std::string &s;
    size_t pos{0};
  };
  json = slurp("fixtures/wx_geocode_75019.json");
  StringSource geo(json);
  CHECK(parse_geocode_from(geo, p) && p.name == "Coppell, Texas");
  std::string fc = slurp("fixtures/wx_forecast_coppell.json");
  StringSource fsrc(fc);
  WxForecast f0;
  CHECK(parse_forecast_from(fsrc, f0) && f0.valid && wx_deg(f0.t10, true) == 76);

  // The recorded forecast in tenths of a degree F, the days from its dates.
  WxForecast f;
  json = slurp("fixtures/wx_forecast_coppell.json");
  CHECK(parse_forecast(json, f));
  CHECK(f.valid);
  CHECK_EQ(wx_deg(f.t10, true), 76);
  CHECK_EQ(f.code, 3);
  CHECK(!f.night);
  CHECK_EQ(wx_deg(f.today.hi10, true), 82);
  CHECK_EQ(wx_deg(f.today.lo10, true), 67);
  CHECK_EQ(std::string(weekday_text(f.today.wday)), std::string("Thu"));
  CHECK_EQ(wx_deg(f.next[0].hi10, true), 73);
  CHECK_EQ(wx_deg(f.next[0].lo10, true), 66);
  CHECK_EQ(f.next[0].code, 51);
  CHECK_EQ(std::string(weekday_text(f.next[0].wday)), std::string("Fri"));
  CHECK_EQ(wx_deg(f.next[1].hi10, true), 68);
  CHECK_EQ(f.next[1].code, 63);
  CHECK_EQ(std::string(weekday_text(f.next[1].wday)), std::string("Sat"));
  CHECK_EQ(f.day0, wx_days_from_civil(2026, 10, 29));
  CHECK(!f.has_later);  // recorded with three days
  CHECK_EQ(f.elev_m, 159);
  // After midnight the first day is yesterday's: a three-day forecast can't
  // move on, so it goes; a four-day one moves on a day; two days behind goes.
  WxForecast old3 = f;
  CHECK(!wx_roll_day(old3, f.day0));
  CHECK(old3.valid && old3.today.hi10 == f.today.hi10);
  CHECK(wx_roll_day(old3, f.day0 + 1));
  CHECK(!old3.valid);
  CHECK_EQ(wx_days_from_civil(1970, 1, 1), 0);
  CHECK_EQ(wx_days_from_civil(2026, 11, 5), 20762);
  CHECK_EQ(wx_days_from_civil(2000, 3, 1), 11017);
  CHECK_EQ(wx_days_from_date("2026-11-05"), 20762);
  CHECK_EQ(wx_days_from_date("not a date"), 0);
  CHECK_EQ(wx_days_from_date(nullptr), 0);
  json = "{\"current\":{\"temperature_2m\":50,\"weather_code\":0,\"is_day\":0},\"daily\":{\"time\":[\"2026-11-05\","
         "\"2026-11-06\",\"2026-11-07\",\"2026-11-08\"],\"weather_code\":[0,3,61,71],\"temperature_2m_max\":[60,61,62,63],"
         "\"temperature_2m_min\":[40,41,42,43]}}";
  WxForecast f4;
  CHECK(parse_forecast(json, f4));
  CHECK(f4.has_later && f4.later.hi10 == 630 && f4.later.code == 71);
  CHECK_EQ(std::string(weekday_text(f4.later.wday)), std::string("Sun"));
  WxForecast rolled = f4;
  CHECK(wx_roll_day(rolled, f4.day0 + 1));
  CHECK(rolled.valid);
  CHECK_EQ(rolled.day0, f4.day0 + 1);
  CHECK_EQ(rolled.today.hi10, 610);  // Friday's high, not Thursday's
  CHECK_EQ(rolled.next[0].hi10, 620);
  CHECK_EQ(rolled.next[1].hi10, 630);
  CHECK_EQ(std::string(weekday_text(rolled.next[1].wday)), std::string("Sun"));
  CHECK(!wx_roll_day(rolled, f4.day0 + 1));  // once a day
  CHECK(wx_roll_day(rolled, f4.day0 + 2));   // no fifth day to move to
  CHECK(!rolled.valid);
  rolled = f4;
  CHECK(wx_roll_day(rolled, f4.day0 + 2));
  CHECK(!rolled.valid);
  rolled = f4;
  CHECK(!wx_roll_day(rolled, f4.day0 - 1));  // a time zone to the west: the read again fixes it
  CHECK(rolled.valid && rolled.day0 == f4.day0);
  // The town's height above sea level: Denver's, recorded, then what isn't one.
  CHECK_EQ(f4.elev_m, kWxNoFact);  // a reply without it
  std::string denver = slurp("fixtures/wx_forecast_denver.json");
  CHECK(parse_forecast(denver, f));
  CHECK_EQ(f.elev_m, 1609);
  const std::string rest = json.substr(1);
  const struct {
    const char *sent;
    int m;
  } heights[] = {{"-430.4", -430},  {"0", 0},          {"5099.6", 5100}, {"null", kWxNoFact},
                 {"\"12\"", kWxNoFact}, {"1e9", kWxNoFact}, {"-501", kWxNoFact}, {"9001", kWxNoFact}};
  for (const auto &h : heights) {
    std::string reply = std::string("{\"elevation\":") + h.sent + "," + rest;
    WxForecast at;
    CHECK(parse_forecast(reply, at));
    CHECK_EQ(at.elev_m, h.m);
  }
  // Below zero rounds away from it; night comes from is_day.
  json = "{\"current\":{\"temperature_2m\":-3.5,\"weather_code\":0,\"is_day\":0},\"daily\":{\"time\":[\"2027-01-03\","
         "\"2027-01-04\",\"2027-01-05\"],\"weather_code\":[71,73,0],\"temperature_2m_max\":[1,2,3],"
         "\"temperature_2m_min\":[-10.4,-9,-8]}}";
  CHECK(parse_forecast(json, f));
  CHECK_EQ(f.t10, -35);
  CHECK_EQ(wx_deg(f.t10, true), -4);
  CHECK(f.night);
  CHECK_EQ(wx_deg(f.today.lo10, true), -10);
  CHECK_EQ(std::string(weekday_text(f.today.wday)), std::string("Sun"));
  // Short of three days, or no reading now: a failed read.
  json = "{\"current\":{\"temperature_2m\":70},\"daily\":{\"temperature_2m_max\":[1,2],\"temperature_2m_min\":[1,2]}}";
  CHECK(!parse_forecast(json, f));
  json = "{\"daily\":{\"temperature_2m_max\":[1,2,3],\"temperature_2m_min\":[1,2,3]}}";
  CHECK(!parse_forecast(json, f));
  json = "{\"error\":true,\"reason\":\"Invalid timezone\"}";
  CHECK(!parse_forecast(json, f));

  // Icons and words for the WMO codes; the moon for a clear night.
  CHECK(wx_icon(0, false) == WxIcon::SUN);
  CHECK(wx_icon(1, true) == WxIcon::MOON);
  CHECK(wx_icon(2, true) == WxIcon::PART);
  CHECK(wx_icon(45, false) == WxIcon::FOG);
  CHECK(wx_icon(63, false) == WxIcon::RAIN);
  CHECK(wx_icon(81, false) == WxIcon::RAIN);
  CHECK(wx_icon(75, false) == WxIcon::SNOW);
  CHECK(wx_icon(86, false) == WxIcon::SNOW);
  CHECK(wx_icon(95, false) == WxIcon::STORM);
  CHECK(wx_icon(255, false) == WxIcon::CLOUD);
  CHECK_EQ(std::string(wx_words(2, true)), std::string("Partly cloudy"));
  CHECK_EQ(std::string(wx_words(66, false)), std::string("Icy rain"));
  CHECK_EQ(std::string(wx_words(255, true)), std::string(""));
  // Every weather code Open-Meteo's docs list (https://open-meteo.com/en/docs,
  // read 2026-12-27) has words, in both forms.
  for (int c : {0,  1,  2,  3,  45, 48, 51, 53, 55, 56, 57, 61, 63, 65, 66,
                67, 71, 73, 75, 77, 80, 81, 82, 85, 86, 95, 96, 97, 99}) {
    CHECK(wx_words((uint8_t) c, true)[0] != '\0');
    CHECK(wx_words((uint8_t) c, false)[0] != '\0');
  }
  CHECK_EQ(std::string(wx_words(97, false)), std::string("Storms"));
  // Every word fits a single panel at 5x8 (12 characters) on the narrow form.
  for (int c = 0; c < 100; c++)
    CHECK(strlen(wx_words((uint8_t) c, false)) <= 12);
  CHECK_EQ(wx_temp_text(71), std::string("71\xC2\xB0"));
  CHECK_EQ(wx_hilo_text(80, -2), std::string("80/-2"));

  // What the card says with nothing to draw, and when it has a turn.
  CHECK_EQ(wx_card_text(false, "", false, false), std::string(""));
  CHECK_EQ(wx_card_text(true, "", false, false), std::string("Set a town on the device page"));
  CHECK_EQ(wx_card_text(true, "Xyzzy", true, false), std::string("Town not found"));
  CHECK_EQ(wx_card_text(true, "Coppell", false, false), std::string(""));  // still looking
  CHECK(!wx_card_ready(false, "Coppell", true, true, true, 0, true));
  CHECK(wx_card_ready(true, "", false, false, false, 0, false));
  CHECK(!wx_card_ready(true, "Coppell", false, false, false, 0, false));  // before the first read
  CHECK(wx_card_ready(true, "Coppell", true, true, true, kWxFreshMs - 1, true));
  CHECK(!wx_card_ready(true, "Coppell", true, true, true, kWxFreshMs, true));  // three hours of failed reads

  // Its turn is seconds 40 to 49, after the custom countdown and never over
  // the next game's turn.
  const int64_t min0 = 1760000000 - 1760000000 % 60;
  CHECK(countdown_turn(min0 + 40, false, false, true) == CountdownCard::WEATHER);
  CHECK(countdown_turn(min0 + 49, true, true, true) == CountdownCard::WEATHER);
  CHECK(countdown_turn(min0 + 50, false, true, true) == CountdownCard::CUSTOM);
  CHECK(countdown_turn(min0 + 50, false, false, true) == CountdownCard::NONE);
  CHECK(countdown_turn(min0 + 39, true, false, true) == CountdownCard::NEXT);
  CHECK(countdown_turn(min0 + 40, true, false, false) == CountdownCard::NONE);

  // The lookup keeps the place's country, for the auto unit.
  json = slurp("fixtures/wx_geocode_75019.json");
  CHECK(parse_geocode(json, p) && p.country == "US");
  json = slurp("fixtures/wx_geocode_london.json");
  CHECK(parse_geocode(json, p) && p.country == "GB" && p.name == "London, United Kingdom");
}

// The kickoff forecast and the F/C setting (weather.h).
static void test_kickoff_weather() {
  // One hour, the kickoff's, in UTC: Sunday night in Green Bay is Monday
  // 01:00 UTC.
  CHECK_EQ(wx_utc_hour(1793581200), std::string("2026-11-02T01:00"));
  CHECK_EQ(wx_utc_hour(0), std::string("1970-01-01T00:00"));
  CHECK_EQ(wx_utc_hour(951782400), std::string("2000-02-29T00:00"));
  CHECK_EQ(hour_url(44.51916f, -88.01983f, 1793581200),
           std::string("https://api.open-meteo.com/v1/forecast?latitude=44.5192&longitude=-88.0198"
                       "&hourly=temperature_2m,weather_code,is_day&temperature_unit=fahrenheit&timezone=GMT"
                       "&start_hour=2026-11-02T01:00&end_hour=2026-11-02T01:00"));
  // The recorded hour, and Open-Meteo's answer past 16 days.
  WxHour h;
  std::string json = slurp("fixtures/wx_hour_greenbay.json");
  CHECK(parse_hour(json, h));
  CHECK(h.valid && h.t10 == 555 && h.code == 3 && h.night);
  json = slurp("fixtures/wx_hour_too_far.json");
  CHECK(!parse_hour(json, h));
  json = "{\"hourly\":{\"temperature_2m\":[null],\"weather_code\":[null]}}";
  CHECK(!parse_hour(json, h));
  json = "{\"hourly\":{\"temperature_2m\":[70.2],\"weather_code\":[0],\"is_day\":[1]}}";
  CHECK(parse_hour(json, h) && h.t10 == 702 && !h.night);

  // When the panel reads a forecast of its own: an outdoor sport before the
  // start, not in a dome, ESPN with none, a city, 15 days out at most.
  const int64_t now = 1793000000;
  CHECK(wx_kick_wanted(true, true, 0, false, "Evanston, IL", now + 3600, now));
  CHECK(wx_kick_wanted(true, true, -1, false, "London, England", now + 3600, now));  // soccer says nothing
  CHECK(!wx_kick_wanted(true, true, 1, false, "Atlanta, GA", now + 3600, now));      // a dome
  CHECK(!wx_kick_wanted(true, false, 0, false, "Boston, MA", now + 3600, now));      // hockey
  CHECK(!wx_kick_wanted(true, true, 0, true, "Evanston, IL", now + 3600, now));      // ESPN has one
  CHECK(!wx_kick_wanted(false, true, 0, false, "Evanston, IL", now + 3600, now));    // under way
  CHECK(!wx_kick_wanted(true, true, 0, false, "", now + 3600, now));
  CHECK(wx_kick_wanted(true, true, 0, false, "Evanston, IL", now + kWxKickAheadS, now));
  CHECK(!wx_kick_wanted(true, true, 0, false, "Evanston, IL", now + kWxKickAheadS + 1, now));
  CHECK(wx_kick_wanted(true, true, 0, false, "Evanston, IL", now - 3599, now));  // a late start
  CHECK(!wx_kick_wanted(true, true, 0, false, "Evanston, IL", now - 3600, now));
  CHECK(!wx_kick_wanted(true, true, 0, false, "Evanston, IL", now + 3600, 0));  // no clock

  // F or C: the setting, else the town's country, else the time zone.
  CHECK(wx_fahrenheit(kWxUnitAuto, "US", "Europe/London"));
  CHECK(!wx_fahrenheit(kWxUnitAuto, "GB", "America/Chicago"));
  CHECK(wx_fahrenheit(kWxUnitAuto, "", "America/Chicago"));
  CHECK(wx_fahrenheit(kWxUnitAuto, "", "Pacific/Honolulu"));
  CHECK(!wx_fahrenheit(kWxUnitAuto, "", "America/Halifax"));
  CHECK(!wx_fahrenheit(kWxUnitAuto, "", "UTC"));
  CHECK(wx_fahrenheit(kWxUnitAuto, "PR", "UTC"));
  CHECK(!wx_fahrenheit(kWxUnitC, "US", "America/Chicago"));
  CHECK(wx_fahrenheit(kWxUnitF, "DE", "Europe/Berlin"));
  // Tenths of a degree F in whole degrees, half away from zero.
  CHECK_EQ(wx_deg(540, true), 54);
  CHECK_EQ(wx_deg(540, false), 12);   // 12.2
  CHECK_EQ(wx_deg(320, false), 0);
  CHECK_EQ(wx_deg(329, false), 1);    // 0.5
  CHECK_EQ(wx_deg(328, false), 0);    // 0.44
  CHECK_EQ(wx_deg(-35, true), -4);
  CHECK_EQ(wx_deg(-35, false), -20);  // -19.7
  CHECK_EQ(wx_deg(-400, false), -40);
  CHECK_EQ(wx_deg(2120, false), 100);
  CHECK_EQ(wx_ticker_text(540, false, "Clear"), std::string("12C Clear"));
  CHECK_EQ(wx_ticker_text(555, true, ""), std::string("56F"));
  CHECK_EQ(espn_wx_words("54F Clear"), std::string("Clear"));
  CHECK_EQ(espn_wx_words("72F"), std::string(""));
  CHECK_EQ(espn_wx_words("80F Mostly sunny"), std::string("Mostly sunny"));

  // ESPN's icon: AccuWeather's number, else the words; then the sun or the
  // moon for the kickoff's hour.
  CHECK(accu_icon(1) == (uint8_t) WxIcon::SUN);
  CHECK(accu_icon(33) == (uint8_t) WxIcon::MOON);
  CHECK(accu_icon(35) == (uint8_t) WxIcon::PART);
  CHECK(accu_icon(7) == (uint8_t) WxIcon::CLOUD);
  CHECK(accu_icon(18) == (uint8_t) WxIcon::RAIN);
  CHECK(accu_icon(15) == (uint8_t) WxIcon::STORM);
  CHECK(accu_icon(22) == (uint8_t) WxIcon::SNOW);
  CHECK(accu_icon(11) == (uint8_t) WxIcon::FOG);
  CHECK(accu_icon(0) == kWxIconNone);
  CHECK(accu_icon(9) == kWxIconNone);  // AccuWeather has no 9 or 10
  CHECK(words_icon("Mostly Sunny") == (uint8_t) WxIcon::SUN);
  CHECK(words_icon("Partly cloudy") == (uint8_t) WxIcon::PART);
  CHECK(words_icon("Mostly cloudy w/ t-storms") == (uint8_t) WxIcon::STORM);
  CHECK(words_icon("Rain and snow") == (uint8_t) WxIcon::SNOW);
  CHECK(words_icon("Showers") == (uint8_t) WxIcon::RAIN);
  CHECK(words_icon("Ice") == (uint8_t) WxIcon::SNOW);
  CHECK(words_icon("Nice") == kWxIconNone);
  CHECK(words_icon("Windy") == kWxIconNone);
  CHECK(espn_wx_icon(0, "Clear") == (uint8_t) WxIcon::SUN);
  CHECK(espn_wx_icon(34, "Mostly clear") == (uint8_t) WxIcon::MOON);
  CHECK(espn_wx_icon(0, "") == kWxIconNone);
  CHECK(wx_icon_at((uint8_t) WxIcon::MOON, false) == (uint8_t) WxIcon::SUN);  // NU's 11 AM kickoff, read at night
  CHECK(wx_icon_at((uint8_t) WxIcon::SUN, true) == (uint8_t) WxIcon::MOON);
  CHECK(wx_icon_at((uint8_t) WxIcon::RAIN, true) == (uint8_t) WxIcon::RAIN);
  // The sun or the moon by the sun at the venue. NU's 11 AM kickoff (16:00
  // UTC, CDT) is daytime; Sunday night in Green Bay (01:20 UTC Monday, 7:20 PM
  // CST after the change back) is dark, and so is a 7:30 PM Eastern November
  // game a Pacific panel sees as 4:30 PM.
  float lat = 0, lon = 0;
  CHECK(wx_state_spot("Evanston, IL", lat, lon) && lat == 41 && lon == -88);
  CHECK(wx_state_spot("San Diego, California", lat, lon) && lat == 35 && lon == -119);
  CHECK(wx_state_spot("Honolulu, HI", lat, lon) && lat == 21 && lon == -158);
  CHECK(!wx_state_spot("London, England", lat, lon));
  CHECK(!wx_state_spot("Foxborough", lat, lon));
  CHECK_EQ(wx_venue_dark(1792857600, "Evanston, IL"), 0);         // 2026-10-24 16:00 UTC
  CHECK_EQ(wx_venue_dark(1793582400, "Green Bay, WI"), 1);        // 2026-11-02 01:20 UTC
  CHECK_EQ(wx_venue_dark(1794961800, "East Rutherford, NJ"), 1);  // 2026-11-18 00:30 UTC
  CHECK_EQ(wx_venue_dark(1794961800, "Glendale, AZ"), 1);         // 5:30 PM there, after sunset in November
  CHECK_EQ(wx_venue_dark(1794961800 - 3600, "Glendale, AZ"), 0);  // 4:30 PM
  CHECK_EQ(wx_venue_dark(1796602500, "Green Bay, WI"), 1);        // 2026-12-06 6:15 PM CST
  CHECK_EQ(wx_venue_dark(1793484000, "Evanston, IL"), 0);         // 2026-10-31 5 PM CDT
  CHECK_EQ(wx_venue_dark(1793491200, "Evanston, IL"), 1);         // 7 PM CDT
  CHECK_EQ(wx_venue_dark(1812849300, "Chicago, IL"), 0);          // 2027-06-12 8:15 PM CDT, still light
  CHECK_EQ(wx_venue_dark(1794961800, "London, England"), -1);     // abroad: ESPN's icon as it is
  CHECK_EQ(wx_venue_dark(1793570400, "Miami Gardens, FL"), 0);    // 2026-11-01 5 PM EST, sunset at 5:39
  CHECK_EQ(wx_venue_dark(1793577600, "Miami Gardens, FL"), 1);    // 7 PM EST
  CHECK_EQ(wx_venue_dark(1825110000, "Denver, CO"), 0);           // 2027-11-01 5 PM, still daylight time
  CHECK_EQ(wx_venue_dark(1785566700, "Honolulu, HI"), 1);         // 2026-07-31 8:45 PM HST
  CHECK_EQ(wx_venue_dark(0, "Miami Gardens, FL"), -1);
  // Sunrise and sunset as Open-Meteo has them, to 3 minutes either way.
  struct Sun {
    int64_t t;
    float lat, lon;
    bool rise;
  };
  static const Sun kSun[] = {
      {1793532540, 25.96f, -80.24f, true},    // Miami, 2026-11-01 6:29 AM EST
      {1793572740, 25.96f, -80.24f, false},   // 5:39 PM
      {1794961500, 33.53f, -112.26f, false},  // Glendale, AZ, 2026-11-17 5:25 PM MST
      {1782095460, 39.74f, -105.02f, false},  // Denver, 2026-06-21 8:31 PM MDT
  };
  for (const auto &x : kSun) {
    CHECK_EQ(wx_sun_down(x.t - 180, x.lat, x.lon), x.rise);
    CHECK_EQ(wx_sun_down(x.t + 180, x.lat, x.lon), !x.rise);
  }
  CHECK_EQ(wx_venue_dark(1783393200, "Chicago, IL"), 1);          // 2026-07-07 03:00 UTC, 10 PM CDT
  CHECK_EQ(wx_venue_dark(1783447200, "Chicago, IL"), 0);          // 1 PM CDT
  WxCivil c = wx_civil(1793582400);
  CHECK(c.year == 2026 && c.month == 11 && c.day == 2 && c.hour == 1);

  // When a weather read may start: with the next ESPN read 25 s or more
  // away. Favorite teams re-runs its choice every second, so the gap comes
  // from the favorites' own reads: schedules read a minute ago next come in
  // six hours, which leaves room; one never read, or failed, is due.
  const uint32_t t = 10000000, kRetry = 60000, kSched = 6 * 3600 * 1000;
  CHECK(wx_gap_ok(wx_fav_read_in_ms(false, t - 60000, t, kRetry, kSched)));
  CHECK_EQ(wx_fav_read_in_ms(false, t - 60000, t, kRetry, kSched), kSched - 60000);
  CHECK_EQ(wx_fav_read_in_ms(true, 0, t, kRetry, kSched), 0u);
  CHECK_EQ(wx_fav_read_in_ms(true, t - 50000, t, kRetry, kSched), 10000u);
  CHECK(!wx_gap_ok(wx_fav_read_in_ms(true, t - 50000, t, kRetry, kSched)));
  CHECK_EQ(wx_due_in_ms(t - 20000, 60000, t), 40000u);
  CHECK_EQ(wx_due_in_ms(0, 60000, t), 0u);
  CHECK_EQ(wx_due_in_ms(t - 70000, 60000, t), 0u);
  CHECK(wx_gap_ok(kWxEspnGapMs) && !wx_gap_ok(kWxEspnGapMs - 1));
  // Favorite teams while ESPN's reads back off: no favorite is read until
  // the wait is over, so the gap is the wait left. Ten minutes started a
  // minute ago leaves nine, room for the weather; with 20 s left there is
  // none, and once it is over the favorites' own times decide.
  CHECK_EQ(backoff_left_ms(t - 60000, 600000, t), 540000u);
  CHECK(wx_gap_ok(backoff_left_ms(t - 60000, 600000, t)));
  CHECK(!wx_gap_ok(backoff_left_ms(t - 580000, 600000, t)));
  CHECK_EQ(backoff_left_ms(t - 600000, 600000, t), 0u);
  CHECK_EQ(backoff_left_ms(t - 700000, 600000, t), 0u);
  CHECK_EQ(backoff_left_ms(t, 0, t), 0u);                         // none running
  CHECK_EQ(backoff_left_ms(0xFFFFFF00u, 600000, 0x100u), 599488u);  // across millis()' wrap

  // A new town's lookup and first forecast go during a live game: its polls
  // every 10 s leave no gap, and setup's Where's home waits on the place and
  // its weather. A later forecast still waits for the gap, and a new town's
  // reads still let the board's read after a settings change go first.
  const bool live_gap = wx_gap_ok(10000);  // a live game: the next poll 10 s off
  CHECK(!live_gap);
  CHECK(wx_read_may_start(live_gap, false, true));    // the new town's reads, mid-game
  CHECK(!wx_read_may_start(live_gap, false, false));  // a later forecast waits
  CHECK(!wx_read_may_start(live_gap, true, true));    // the board's read first
  CHECK(wx_read_may_start(true, false, false));       // a gap: either read
  CHECK(wx_read_may_start(true, false, true));
  CHECK(wx_read_may_start(true, true, true));  // a picked page reads no ESPN

  // A live game holds the forecast until it ends, but not the place's first
  // one, nor a page's that shows the weather: the Weather page, or the Clock
  // with its weather (12/5: a town typed mid-game had its place and no weather
  // until the final).
  CHECK(wx_live_holds(true, false, false));   // a later forecast, mid-game
  CHECK(!wx_live_holds(true, false, true));   // the new town's first
  CHECK(!wx_live_holds(true, true, false));   // a page with the weather up
  CHECK(!wx_live_holds(false, false, false)); // no game live
}

// The FCC screen (regulatory.h): every page fits its board, and the words
// come out whole.
static void test_regulatory() {
  CHECK(reg_wrap("Contains FCC~ID:", 13) == (std::vector<std::string>{"Contains", "FCC ID:"}));
  CHECK(reg_wrap("Contains FCC~ID:", 21) == (std::vector<std::string>{"Contains FCC ID:"}));
  CHECK(reg_wrap("2AC7Z-ESPS3WROOM2", 13) == (std::vector<std::string>{"2AC7Z-", "ESPS3WROOM2"}));
  CHECK(reg_wrap("2AC7Z-ESPS3WROOM2", 21) == (std::vector<std::string>{"2AC7Z-ESPS3WROOM2"}));
  CHECK(reg_wrap("abcdefghij", 4) == (std::vector<std::string>{"abcd", "efgh", "ij"}));
  CHECK(reg_wrap("  a  b ", 4) == (std::vector<std::string>{"a b"}));
  CHECK(reg_wrap("text", 0).empty());
  CHECK(reg_pages(0, 7).empty());
  CHECK_EQ(reg_layout(64).cols, (size_t) 13);
  CHECK_EQ(reg_layout(128).cols, (size_t) 21);
  CHECK(reg_layout(128).big && !reg_layout(64).big);
  for (int width : {64, 128}) {
    const RegLayout lay = reg_layout(width);
    // Room for the page number in the bottom 8 px
    CHECK(lay.rows * (lay.big ? 12 : 8) <= 56);
    CHECK(lay.cols * (lay.big ? 6 : 5) <= (size_t) width + 1);
    const auto pages = reg_pages(lay.cols, lay.rows);
    CHECK_EQ(pages.size(), (size_t) 5);
    std::string statement;
    for (size_t p = 0; p < pages.size(); p++) {
      size_t rows = 0;
      size_t start = 0;
      while (start <= pages[p].size()) {
        size_t nl = pages[p].find('\n', start);
        const std::string line = pages[p].substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        rows++;
        CHECK(!line.empty() && line.size() <= lay.cols);
        // A 13th letter on 64 px loses its fifth column, which only these use
        if (line.size() * 5 > (size_t) width && !lay.big)
          CHECK(std::string("T#&+^~").find(line.back()) == std::string::npos);
        if (p > 0)
          statement += (statement.empty() ? "" : " ") + line;
        if (nl == std::string::npos)
          break;
        start = nl + 1;
      }
      CHECK(rows <= lay.rows);
    }
    // The statement word for word, and the label on the first page
    CHECK_EQ(statement, std::string(kRegPart15));
    CHECK(pages[0].find("Model GDS-1") != std::string::npos);
    CHECK(pages[0].find("Game Day") != std::string::npos);
    CHECK(pages[0].find("FCC ID:") != std::string::npos);
  }
  const auto small = reg_pages(13, 7);
  CHECK_EQ(small[0], std::string("Game Day\nScoreboard\nModel GDS-1\nContains\nFCC ID:\n2AC7Z-\nESPS3WROOM2"));
  const auto wide = reg_pages(21, 4);
  CHECK_EQ(wide[0], std::string("Game Day Scoreboard\nModel GDS-1\nContains FCC ID:\n2AC7Z-ESPS3WROOM2"));
}

// "Name 0" to "Name n-1", one per line.
static std::string names_of(int n) {
  std::string s;
  for (int i = 0; i < n; i++)
    s += "Name " + std::to_string(i) + "\n";
  return s;
}

static void test_message() {
  // Cleaning: the saved text keeps its lines, a list entry is one line.
  CHECK_EQ(message_clean("  Wings $5 \r\n\n\tPints $3  \n", kMsgTextMax, true), std::string("Wings $5\nPints $3"));
  CHECK_EQ(message_clean("a\nb", kMsgTextMax, false), std::string("a b"));
  CHECK_EQ(message_clean("Happy birthday \xF0\x9F\x8E\x82 Sam", kMsgTextMax, true), std::string("Happy birthday Sam"));
  CHECK_EQ(message_clean("\xE2\x9D\xA4\xEF\xB8\x8F Go team", kMsgTextMax, true), std::string("Go team"));
  CHECK_EQ(message_clean("\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x8D\xB3", kMsgTextMax, true), std::string(""));
  CHECK_EQ(message_clean("bell\x07 rings", kMsgTextMax, true), std::string("bell rings"));
  // Latin-1 and the rest stay for panel_text() to map.
  CHECK_EQ(message_clean("Jos\xC3\xA9\xE2\x80\x99s", kMsgTextMax, true), std::string("Jos\xC3\xA9\xE2\x80\x99s"));
  // Cut at the cap, never inside a character, and no trailing space.
  CHECK_EQ(message_clean("abc\xC3\xA9", 4, true), std::string("abc"));
  // 200 accented letters from Home Assistant are 400 bytes: the banner keeps
  // the first 100, none cut in half.
  std::string accents, kept;
  for (int i = 0; i < 200; i++)
    (i < 100 ? kept : accents) += "\xC3\xA9";
  CHECK_EQ(message_clean(kept + accents, kMsgTextMax, true), kept);
  CHECK_EQ(message_clean("ab cd", 3, true), std::string("ab"));
  CHECK_EQ(message_clean(std::string(300, 'x'), kMsgTextMax, true).size(), kMsgTextMax);
  // A byte that isn't UTF-8 is left out: the state document carries the
  // message, and the apps' JSON readers refuse one with such a byte.
  CHECK_EQ(message_clean("a\x80" "b", kMsgTextMax, true), std::string("ab"));
  CHECK_EQ(message_clean("Caf\xE9", kMsgTextMax, true), std::string("Caf"));
  CHECK_EQ(message_clean("A\xE0\x81\x81" "B\xED\xA0\x80" "C", kMsgTextMax, true), std::string("ABC"));
  // A list line cut inside a character, with an emoji dropped so it ends up
  // under the cap: the cut-off lead byte goes too.
  {
    std::string line = "\xF0\x9F\x8E\x82" + std::string(kMsgLineMax - 1, 'x') + "\xC3\xA9\n";
    auto r = read_list(line, 0, 4, 64);
    CHECK_EQ(r.list(), std::string(kMsgLineMax - 1, 'x'));
  }

  CHECK(msg_url_ok(""));
  CHECK(msg_url_ok("http://192.168.1.20/names.txt"));
  CHECK(msg_url_ok("https://gist.githubusercontent.com/x/raw/messages.txt"));
  CHECK(!msg_url_ok("https://"));
  CHECK(!msg_url_ok("ftp://example.com/a.txt"));
  CHECK(!msg_url_ok("example.com/a.txt"));
  CHECK(!msg_url_ok("http://exa mple.com/"));
  CHECK(!msg_url_ok("http://example.com/\xC3\xA9"));
  CHECK(!msg_url_ok("http://" + std::string(kMsgUrlMax, 'a')));

  CHECK_EQ(clamp_say_secs(0), kSayDefaultSecs);
  CHECK_EQ(clamp_say_secs(-4), kSayDefaultSecs);
  CHECK_EQ(clamp_say_secs(30), 30);
  CHECK_EQ(clamp_say_secs(100000), kSaySecsMax);
  // The seconds asked for, unless the text takes longer to roll by.
  CHECK_EQ(say_hold_ms(10, 0), 10000u);
  CHECK_EQ(say_hold_ms(10, 14666), 14666u);
  CHECK_EQ(say_hold_ms(3, 14666), 14666u);
  CHECK_EQ(say_hold_ms(30, 14666), 30000u);
  CHECK_EQ(say_hold_ms(kSaySecsMax, 14666), 600000u);
  CHECK_EQ(clamp_msg_every(-1), 0);
  CHECK_EQ(clamp_msg_every(99), kMsgEveryMax);

  std::string list = "Ann\nBo\nCy\nDee\nEd";
  CHECK_EQ(msg_count(list), 5u);
  CHECK_EQ(msg_count(std::string()), 0u);
  CHECK_EQ(msg_entries(list, 0, 2), std::string("Ann\nBo"));
  CHECK_EQ(msg_entries(list, 3, 4), std::string("Dee\nEd"));
  CHECK_EQ(msg_entries(list, 5, 4), std::string(""));

  // The reader: every piece size gives the same list.
  std::string file = "\xEF\xBB\xBFJane Doe\r\n\r\n  John Smith  \r\n# not a comment\nZo\xC3\xAB\n" + std::string(100, 'L') + "\nlast";
  for (size_t step : {1, 3, 7, 512}) {
    auto r = read_list(file, 0, kMsgChunkLines, step);
    CHECK(r.eof());
    CHECK_EQ(r.kept(), 6u);
    CHECK_EQ(msg_entries(r.list(), 0, 4), std::string("Jane Doe\nJohn Smith\n# not a comment\nZo\xC3\xAB"));
    CHECK_EQ(msg_entries(r.list(), 4, 1), std::string(kMsgLineMax, 'L'));
    CHECK_EQ(msg_entries(r.list(), 5, 1), std::string("last"));
  }
  // A web page in the file's place, at every piece size: a share page, one in
  // capitals after a byte order mark and blank lines, and pages that start
  // with some other tag, which only the Content-Type gives away.
  for (size_t step : {1, 3, 7, 512}) {
    auto page = [&](const std::string &type, const std::string &text) {
      return msg_web_page(type, read_list(text, 0, kMsgChunkLines, step).head());
    };
    const std::string share = "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<title>names.txt</title>\n";
    CHECK(page("text/html; charset=utf-8", share));
    CHECK(page("text/plain", share));
    CHECK(page("", share));
    CHECK(page("", "\xEF\xBB\xBF\r\n  <!doctype HTML PUBLIC \"-//W3C//DTD HTML 4.01//EN\">"));
    CHECK(page("", "<HTML><body>Sign in to Guest Wi-Fi</body></HTML>"));
    CHECK(page("text/html", "<!-- sign in --><html>"));
    CHECK(page("Text/HTML", "\n<meta http-equiv=\"refresh\" content=\"0; url=/login\">"));
    // Text files with a '<' in them, the first entry's included.
    CHECK(!page("text/plain", "<3 Grandma\nSam\n"));
    CHECK(!page("text/plain; charset=utf-8", "<b>Ann</b>\nBo\n"));
    CHECK(!page("", "<!doc\nSam\n"));
    CHECK(!page("text/plain", "Kids < 5 eat free\n<html> class at 7\n"));
    // Plain names a home server's script sends as text/html.
    CHECK(!page("text/html; charset=UTF-8", "Sam\nAva <3\nLeo\n"));
    // One whose first entry starts with a '<' that opens no tag.
    CHECK(!page("text/html", "<3 Grandma\nSam\n"));
    CHECK(!page("text/html", "< 5 free\nSam\n"));
    CHECK(!page("text/html", "<"));
    CHECK(page("text/html", "<div>Sign in</div>"));
    CHECK(page("text/html", "<?xml version=\"1.0\"?><html>"));
    CHECK(page("text/html", "</div><p>Sign in"));
    CHECK(!page("text/html", ""));
    CHECK(!page("text/html", "\xC3\x89lodie\nSam\n"));
    // The entries themselves read as they did.
    CHECK_EQ(read_list("<3 Grandma\nKids < 5\n", 0, kMsgChunkLines, step).list(), std::string("<3 Grandma\nKids < 5"));
  }
  // A read further down a long list still sees the top of the file.
  CHECK(msg_web_page("", read_list("<html>\n" + names_of(400), 250, kMsgChunkLines, 64).head()));
  // A window into a long list: entries 250-349 of 1000, and it stops reading
  // as soon as it has them.
  const std::string names = names_of(1000);
  auto w = read_list(names, 250, kMsgChunkLines, 64);
  CHECK(!w.eof());
  CHECK(w.full());
  CHECK_EQ(w.seen(), 350u);
  CHECK_EQ(msg_entries(w.list(), 0, 1), std::string("Name 250"));
  CHECK_EQ(msg_entries(w.list(), 99, 1), std::string("Name 349"));
  CHECK(w.bytes() < names.size() / 2);
  // The last window runs to the end.
  auto tail = read_list(names, 950, kMsgChunkLines, 64);
  CHECK(tail.eof());
  CHECK_EQ(tail.kept(), 50u);
  // A window past the end keeps nothing.
  auto past = read_list(names, 5000, kMsgChunkLines, 64);
  CHECK(past.eof());
  CHECK_EQ(past.kept(), 0u);
  CHECK_EQ(past.seen(), 1000u);

  // Paging: a short list from the top, wrapping round.
  MsgPage p = msg_next_page(0, 0, 5, true, false, kMsgPageLines);
  CHECK(!p.read);
  CHECK_EQ(p.first, 0u);
  CHECK_EQ(p.count, 4u);
  CHECK_EQ(p.next, 4u);
  p = msg_next_page(4, 0, 5, true, false, kMsgPageLines);
  CHECK_EQ(p.count, 1u);
  CHECK_EQ(p.next, 0u);  // back to the top
  // Stale at the top: read it again.
  p = msg_next_page(0, 0, 5, true, true, kMsgPageLines);
  CHECK(p.read);
  CHECK_EQ(p.next, 0u);
  // Not stale in the middle: keep going.
  p = msg_next_page(4, 0, 5, true, true, kMsgPageLines);
  CHECK(!p.read);
  // A long list: the window ends, read the next one from where it stopped.
  p = msg_next_page(96, 0, 100, false, false, kMsgPageLines);
  CHECK_EQ(p.count, 4u);
  CHECK_EQ(p.next, 100u);
  p = msg_next_page(100, 0, 100, false, false, kMsgPageLines);
  CHECK(p.read);
  CHECK_EQ(p.next, 100u);
  // The last window of a long list ends: back to the top, which needs a read.
  p = msg_next_page(950, 900, 50, true, false, kMsgPageLines);
  CHECK(p.read);
  CHECK_EQ(p.next, 0u);
  // Nothing read yet.
  p = msg_next_page(0, 0, 0, false, false, kMsgPageLines);
  CHECK(p.read);
  // An empty file: nothing to show until it is stale.
  p = msg_next_page(0, 0, 0, true, false, kMsgPageLines);
  CHECK(!p.read);
  CHECK_EQ(p.count, 0u);
  CHECK(msg_next_page(0, 0, 0, true, true, kMsgPageLines).read);

  // Turns: every 2 minutes for a page, or holding the board.
  CHECK(msg_turn(false, true, false, 999999, 2, kMsgPageMs) == MsgTurn::NONE);
  CHECK(msg_turn(false, true, true, 0, 2, kMsgPageMs) == MsgTurn::HIDE);
  CHECK(msg_turn(true, false, true, 0, 2, kMsgPageMs) == MsgTurn::HIDE);  // a game went live
  CHECK(msg_turn(true, true, false, 119999, 2, kMsgPageMs) == MsgTurn::NONE);
  CHECK(msg_turn(true, true, false, 120000, 2, kMsgPageMs) == MsgTurn::SHOW);
  CHECK(msg_turn(true, true, true, kMsgPageMs - 1, 2, kMsgPageMs) == MsgTurn::NONE);
  CHECK(msg_turn(true, true, true, kMsgPageMs, 2, kMsgPageMs) == MsgTurn::HIDE);
  CHECK(msg_turn(true, true, false, 0, 0, kMsgPageMs) == MsgTurn::SHOW);
  CHECK(msg_turn(true, true, true, kMsgPageMs, 0, kMsgPageMs) == MsgTurn::NEXT);
  // The panel's trouble line wins over the card: three missed ESPN reads in a
  // row, a sign-in Wi-Fi, or no internet. Not two misses, which the ticker
  // doesn't call stale either.
  CHECK(!msg_trouble(0, false, false));
  CHECK(!msg_trouble(2, false, false));
  CHECK(msg_trouble(3, false, false));
  CHECK(msg_trouble(255, false, false));
  CHECK(msg_trouble(0, true, false));
  CHECK(msg_trouble(0, false, true));
  // Trouble starts with the card up (every 0, holding the board): it comes
  // down; while trouble lasts it stays down; once it clears it comes straight
  // back on every 0, and after its wait on every N
  CHECK(msg_turn(true, !msg_trouble(3, false, false), true, 0, 0, kMsgPageMs) == MsgTurn::HIDE);
  CHECK(msg_turn(true, !msg_trouble(3, false, false), false, 999999, 0, kMsgPageMs) == MsgTurn::NONE);
  CHECK(msg_turn(true, !msg_trouble(0, true, false), false, 999999, 0, kMsgPageMs) == MsgTurn::NONE);
  CHECK(msg_turn(true, !msg_trouble(0, false, true), false, 999999, 0, kMsgPageMs) == MsgTurn::NONE);
  CHECK(msg_turn(true, !msg_trouble(0, false, false), false, 0, 0, kMsgPageMs) == MsgTurn::SHOW);
  CHECK(msg_turn(true, !msg_trouble(0, false, false), false, 60000, 2, kMsgPageMs) == MsgTurn::NONE);
  CHECK(msg_turn(true, !msg_trouble(0, false, false), false, 120000, 2, kMsgPageMs) == MsgTurn::SHOW);
}

// A settings change writes flash at once, except while a /gameday/set request
// or a settings restore applies its keys: those fold into one write when the
// outermost batch ends.
static void test_prefs_sync() {
  PrefsSyncGate g;
  CHECK(g.request());  // a lone change writes now
  CHECK(!g.batching());
  g.begin();
  CHECK(g.batching());
  CHECK(!g.request());  // inside a request: owed, not written yet
  CHECK(!g.request());
  CHECK(g.end());  // one write for the whole request
  CHECK(!g.batching());
  g.begin();
  CHECK(!g.end());  // a request that changed nothing writes nothing
  CHECK(g.request());  // and the gate is open again
  // A restore runs the set keys inside its own batch: the inner end owes
  // nothing yet, the outer one writes once.
  g.begin();
  g.begin();
  CHECK(!g.request());
  CHECK(!g.end());
  CHECK(g.batching());
  CHECK(!g.request());
  CHECK(g.end());
  CHECK(!g.batching());
  CHECK(!g.end());  // an extra end is harmless
  CHECK(g.request());
}

// The state document has a gate of its own beside the flash write's: a restore
// builds it once, after its last setting, however many ask.
static void test_state_build_gate() {
  PrefsSyncGate state, flash;
  int builds = 0, writes = 0;
  auto begin = [&]() { flash.begin(); state.begin(); };
  auto changed = [&]() { if (state.request()) builds++; };
  auto end = [&]() {
    if (state.end())
      builds++;
    if (flash.end())
      writes++;
  };
  changed();
  changed();
  CHECK_EQ(builds, 2);  // changes on their own build one each
  builds = 0;
  begin();  // the restore
  begin();  // the set keys inside it
  for (int i = 0; i < 70; i++)
    changed();
  CHECK_EQ(builds, 0);
  end();
  CHECK_EQ(builds, 0);  // the restore still has the schedule and the light to do
  changed();
  end();
  CHECK_EQ(builds, 1);
  CHECK_EQ(writes, 0);  // a build asked for writes no flash
  begin();
  begin();
  end();
  end();
  CHECK_EQ(builds, 1);  // nothing changed, nothing built
  begin();
  CHECK(!flash.request());
  end();
  CHECK_EQ(writes, 1);
  CHECK_EQ(builds, 1);  // and a flash write asked for builds nothing
  changed();
  CHECK_EQ(builds, 2);  // open again after the batch
}

static void test_panel_text() {
  using esphome::gameday::panel_text;
  // An iPhone hotspot name (backlog #144)
  CHECK_EQ(panel_text("Sam\xE2\x80\x99s iPhone"), std::string("Sam's iPhone"));
  // A line break is a space in the ticker, and stays one where it's asked for.
  CHECK_EQ(panel_text("Rose Bowl\nFri 7:00 PM"), std::string("Rose Bowl Fri 7:00 PM"));
  CHECK_EQ(panel_text("Hawai\xCA\xBBi Bowl\nFri\t7:00 PM", '\n'), std::string("Hawai'i Bowl\nFri 7:00 PM"));
  CHECK_EQ(panel_text("\xE2\x80\x98Hi\xE2\x80\x99"), std::string("'Hi'"));
  CHECK_EQ(panel_text("Hawai\xCA\xBBi"), std::string("Hawai'i"));
  CHECK_EQ(panel_text("\xE2\x80\x9CHail Mary\xE2\x80\x9D"), std::string("\"Hail Mary\""));
  CHECK_EQ(panel_text("10\xE2\x80\x93" "7 \xE2\x80\x94 run \xE2\x88\x92" "3"), std::string("10-7 - run -3"));
  CHECK_EQ(panel_text("Wait\xE2\x80\xA6"), std::string("Wait..."));
  CHECK_EQ(panel_text("a\xE2\x80\xA2" "b"), std::string("a\xC2\xB7" "b"));
  // Latin-1 letters are in the fonts and pass through untouched.
  CHECK_EQ(panel_text("S\xC3\xA3o Paulo"), std::string("S\xC3\xA3o Paulo"));
  CHECK_EQ(panel_text("Atl\xC3\xA9tico"), std::string("Atl\xC3\xA9tico"));
  CHECK_EQ(panel_text("San Jos\xC3\xA9 State, M\xC3\xBCnchen, Ni\xC3\xB1o, \xC3\x85" "s"),
           std::string("San Jos\xC3\xA9 State, M\xC3\xBCnchen, Ni\xC3\xB1o, \xC3\x85" "s"));
  // Letters past Latin-1 lose the accent.
  CHECK_EQ(panel_text("Don\xC4\x8D" "i\xC4\x87"), std::string("Doncic"));
  CHECK_EQ(panel_text("Be\xC5\x9Fikta\xC5\x9F"), std::string("Besiktas"));
  CHECK_EQ(panel_text("\xC5\x81\xC3\xB3" "d\xC5\xBA"), std::string("L\xC3\xB3" "dz"));
  CHECK_EQ(panel_text("Kad\xC4\xB1k\xC3\xB6y"), std::string("Kadik\xC3\xB6y"));
  CHECK_EQ(panel_text("\xC5\x92uvre"), std::string("OEuvre"));
  CHECK_EQ(panel_text("Ia\xC8\x99i"), std::string("Iasi"));
  // An accent sent as its own character is dropped, keeping the letter.
  CHECK_EQ(panel_text("Pe\xCC\x81rez"), std::string("Perez"));
  // Spaces and invisible characters
  CHECK_EQ(panel_text("a\xC2\xA0" "b\xE2\x80\x89" "c"), std::string("a b c"));
  CHECK_EQ(panel_text("a\xE2\x80\x8B" "b\xC2\xAD" "c\xEF\xBB\xBF"), std::string("abc"));
  CHECK_EQ(panel_text("line\none\ttwo"), std::string("line one two"));
  // Anything else is a '?', never a box.
  CHECK_EQ(panel_text("Home \xF0\x9F\x8F\x88"), std::string("Home ?"));
  CHECK_EQ(panel_text("\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD"), std::string("?"));
  CHECK_EQ(panel_text("\xD0\x9C\xD0\xB8\xD1\x80"), std::string("???"));
  // Broken UTF-8 is one '?' per bad byte and doesn't swallow what follows.
  CHECK_EQ(panel_text("a\x80" "b"), std::string("a?b"));
  CHECK_EQ(panel_text("a\xC3"), std::string("a?"));
  CHECK_EQ(panel_text("a\xE2\x80" "b"), std::string("a??b"));
  CHECK_EQ(panel_text("\xC0\xAF"), std::string("??"));
  CHECK_EQ(panel_text("\xED\xA0\x80"), std::string("???"));
  CHECK_EQ(panel_text(""), std::string(""));
  CHECK_EQ(panel_text("TOUCHDOWN!"), std::string("TOUCHDOWN!"));
  // Every code point up to U+FFFF, and some past it, comes out drawable.
  for (uint32_t cp = 0; cp < 0x20000; cp++) {
    if (cp >= 0xD800 && cp <= 0xDFFF)
      continue;
    std::string s;
    if (cp < 0x80) {
      s += (char) cp;
    } else if (cp < 0x800) {
      s += (char) (0xC0 | (cp >> 6));
      s += (char) (0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      s += (char) (0xE0 | (cp >> 12));
      s += (char) (0x80 | ((cp >> 6) & 0x3F));
      s += (char) (0x80 | (cp & 0x3F));
    } else {
      s += (char) (0xF0 | (cp >> 18));
      s += (char) (0x80 | ((cp >> 12) & 0x3F));
      s += (char) (0x80 | ((cp >> 6) & 0x3F));
      s += (char) (0x80 | (cp & 0x3F));
    }
    const std::string out = panel_text(s);
    if (!panel_drawable(out)) {
      CHECK(panel_drawable(out));
      printf("  U+%04X\n", (unsigned) cp);
      break;
    }
  }
}

// Game day morning (media_lib.h) by the recorded games of Saturday Oct 24,
// 2026: Michigan's at noon Eastern, and Iowa's with no start time yet, which
// ESPN lists at midnight Eastern. Every hour from Thursday to Monday, in the
// panel's own zone: the picture's hours are Saturday's, 6 AM to noon, or to
// the kickoff when that is sooner.
static void test_game_day_morning() {
  const char *was = getenv("TZ");
  const std::string saved = was != nullptr ? was : "";
  const std::string sb = slurp("fixtures/scoreboard_ncaa_tbd.json");
  GameSnapshot iowa, mich;
  CHECK(parse_scoreboard_str(sb, "401858497", 2294, iowa));
  CHECK(iowa.time_tbd);
  CHECK(parse_scoreboard_str(sb, "401858496", 130, mich));
  CHECK(!mich.time_tbd);
  struct Date {
    int month, day_of_month, hour;
  };
  auto local = [](int64_t epoch) {
    const time_t t = (time_t) epoch;
    struct tm out{};
    localtime_r(&t, &out);
    return Date{out.tm_mon + 1, out.tm_mday, out.tm_hour};
  };
  auto hours = [&](const GameSnapshot &game) {
    std::string out;
    const int64_t end = parse_iso8601_z("2026-10-26T12:00Z");
    for (int64_t t = parse_iso8601_z("2026-10-22T12:00Z"); t < end; t += 3600) {
      const Date d = local(t);
      LibNow now;
      now.clock_ok = true;
      now.month = (uint8_t) d.month;
      now.day = (uint8_t) d.day_of_month;
      if (lib_game_morning(now, d.hour, t, lib_game(game, local)))
        out += std::to_string(d.day_of_month) + "@" + std::to_string(d.hour) + " ";
    }
    return out;
  };
  const std::string whole = "24@6 24@7 24@8 24@9 24@10 24@11 ";
  const struct {
    const char *tz, *noon_eastern;
  } zones[] = {
      {"EST5EDT,M3.2.0,M11.1.0", "24@6 24@7 24@8 24@9 24@10 24@11 "},  // noon
      {"CST6CDT,M3.2.0,M11.1.0", "24@6 24@7 24@8 24@9 24@10 "},        // 11 AM
      {"PST8PDT,M3.2.0,M11.1.0", "24@6 24@7 24@8 "},                   // 9 AM
  };
  for (const auto &z : zones) {
    setenv("TZ", z.tz, 1);
    tzset();
    CHECK_EQ(hours(mich), std::string(z.noon_eastern));
    CHECK_EQ(hours(iowa), whole);
    // Under way or over, it is no morning any more, start time or not.
    GameSnapshot on = iowa;
    on.state = GameState::IN;
    CHECK_EQ(hours(on), std::string());
    on.state = GameState::POST;
    CHECK_EQ(hours(on), std::string());
  }
  if (saved.empty())
    unsetenv("TZ");
  else
    setenv("TZ", saved.c_str(), 1);
  tzset();
}

// A game with no kickoff time yet (fixtures recorded 2026-10-14): ESPN lists
// it at midnight Eastern with timeValid false. Every parse carries the flag,
// so the panel says "TBD" and never schedules off the placeholder.

static void test_tbd_kickoff() {
  const uint32_t kIowa = 2294, kMichigan = 130;
  const int64_t placeholder = parse_iso8601_z("2026-10-24T04:00Z");  // midnight Eastern, Sat 10/24

  // The team endpoint: Iowa's next game has no time yet.
  Schedule s;
  CHECK(parse_team_str(slurp("fixtures/team_ncaa_iowa_tbd.json"), s));
  CHECK_EQ(s.event_id, std::string("401858497"));
  CHECK_EQ(s.kickoff_epoch, placeholder);
  CHECK(s.time_tbd);
  CHECK_EQ(s.group, (uint32_t) 5);
  Schedule dal;
  CHECK(parse_team_str(slurp("fixtures/team_nfl_dal.json"), dal));
  CHECK(!dal.time_tbd);

  // The game's scoreboard is the Eastern day of the game, not the day before
  // (20261023 has no Big Ten games at all).
  CHECK(scoreboard_url(League::NCAA, s.group, s.kickoff_epoch, s.time_tbd).find("dates=20261024") !=
        std::string::npos);
  CHECK(scoreboard_url(League::NCAA, s.group, s.kickoff_epoch).find("dates=20261023") != std::string::npos);
  // Standard time: the placeholder is 05:00Z, still the same day.
  CHECK(scoreboard_url(League::NCAA, 5, parse_iso8601_z("2026-11-07T05:00Z"), true).find("dates=20261107") !=
        std::string::npos);

  // The event in the day's scoreboard, and on its own.
  std::string sb = slurp("fixtures/scoreboard_ncaa_tbd.json");
  GameSnapshot g;
  CHECK(parse_scoreboard_str(sb, "401858497", kIowa, g));
  CHECK(g.valid);
  CHECK(g.state == GameState::PRE);
  CHECK(g.time_tbd);
  CHECK_EQ(g.kickoff_epoch, placeholder);
  CHECK_EQ(g.short_detail, std::string("TBD"));
  CHECK_EQ(g.opp_abbr, std::string("MINN"));
  GameSnapshot mich;
  CHECK(parse_scoreboard_str(sb, "401858496", kMichigan, mich));
  CHECK(!mich.time_tbd);
  CHECK_EQ(mich.kickoff_epoch, parse_iso8601_z("2026-10-24T16:00Z"));
  GameSnapshot ev;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_tbd.json"), Sport::FOOTBALL, kIowa, ev));
  CHECK(ev.valid);
  CHECK(ev.time_tbd);
  CHECK_EQ(ev.event_id, std::string("401858497"));

  // The day's scoreboard read for the team's game, and the live scan's wait.
  Schedule day;
  CHECK(parse_team_game_str(sb, kIowa, day));
  CHECK_EQ(day.event_id, std::string("401858497"));
  CHECK(day.time_tbd);
  Schedule mday;
  CHECK(parse_team_game_str(sb, kMichigan, mday));
  CHECK(!mday.time_tbd);
  LiveList live;
  int64_t next = -1;
  CHECK(parse_live_games(sb, live, &next));
  CHECK_EQ(next, parse_iso8601_z("2026-10-24T16:00Z"));

  // The season schedule: five TBD games, then one with a time.
  std::vector<Upcoming> up;
  CHECK(parse_upcoming_str(slurp("fixtures/schedule_ncaa_iowa_tbd.json"), kIowa, 8, up));
  CHECK_EQ(up.size(), (size_t) 6);
  if (up.size() == 6) {
    for (size_t i = 0; i < 5; i++)
      CHECK(up[i].time_tbd);
    CHECK_EQ(up[0].event_id, std::string("401858497"));
    CHECK_EQ(up[0].opp_abbr, std::string("MINN"));
    CHECK(!up[5].time_tbd);
    CHECK_EQ(up[5].kickoff_epoch, parse_iso8601_z("2026-11-27T17:00Z"));
  }

  // The label: the game's day and "TBD". The panel takes the day from noon
  // Eastern; in US Central (UTC-5 in October) the placeholder itself is
  // Friday 11 PM, which is what the ticker used to say.
  const int64_t central = -5 * 3600;
  struct tm wed = utc_tm(parse_iso8601_z("2026-10-14T20:00Z") + central);
  struct tm tue = utc_tm(parse_iso8601_z("2026-10-20T15:00Z") + central);
  struct tm fri = utc_tm(parse_iso8601_z("2026-10-23T15:00Z") + central);
  struct tm kick = utc_tm(tbd_day_epoch(placeholder) + central);
  CHECK_EQ(kickoff_label(utc_tm(placeholder + central), tue), std::string("Fri 11:00 PM"));
  CHECK_EQ(kickoff_label(kick, wed, true), std::string("Oct 24 TBD"));
  CHECK_EQ(kickoff_label(kick, tue, true), std::string("Sat TBD"));
  CHECK_EQ(kickoff_label(kick, fri, true), std::string("Tomorrow TBD"));
  TickerOptions o;
  std::string text = status_text(g, o, kickoff_label(kick, tue, true));
  CHECK(text.find("Sat TBD") != std::string::npos);
  CHECK(text.find(" PM") == std::string::npos);
  CHECK(text.find(" AM") == std::string::npos);
  CHECK_EQ(status_text(g, o, ""), status_text(g, o, "TBD"));  // ESPN's own text when there is no label

  // Favorites: no lock-on 15 minutes before the placeholder, and the today
  // filter goes by the game's day, not Friday night.
  FavRules r;
  r.lockon_s = 15 * 60;
  FavGame f;
  f.valid = true;
  f.state = GameState::PRE;
  f.kickoff_epoch = placeholder;
  CHECK(fav_locked(f, placeholder - 10 * 60, r));
  f.time_tbd = true;
  CHECK(!fav_locked(f, placeholder - 10 * 60, r));
  CHECK(!fav_locked(f, placeholder + 3600, r));
  f.state = GameState::IN;
  CHECK(fav_locked(f, placeholder + 16 * 3600, r));
  f.state = GameState::PRE;
  FavRules friday = r;  // Friday 10/23 in US Central
  friday.day_start = parse_iso8601_z("2026-10-23T05:00Z");
  friday.day_end = friday.day_start + 86400;
  FavRules saturday = r;
  saturday.day_start = friday.day_end;
  saturday.day_end = saturday.day_start + 86400;
  int64_t fri_night = parse_iso8601_z("2026-10-24T02:00Z");
  CHECK(!fav_idle_ok(f, fri_night, friday, true));
  CHECK(fav_idle_ok(f, fri_night, saturday, true));
  f.time_tbd = false;
  CHECK(fav_idle_ok(f, fri_night, friday, true));  // the old reading of the placeholder

  // The boot cache has no room for the flag: a TBD game saves a blank record,
  // so the next boot reads the team endpoint.
  TeamCache c;
  CHECK(team_cache_save(s, League::NCAA, kIowa, placeholder - 5 * 86400, c));
  Schedule back;
  CHECK(!team_cache_load(c, League::NCAA, kIowa, placeholder - 5 * 86400 + 60, back));
}

// json() as text, checking that it adds to what the reply already has.
static std::string wifi_text(const WifiHistory &w, uint32_t now_s, bool connected, int8_t rssi) {
  PsString out = "before";
  w.json(out, now_s, connected, rssi);
  CHECK_EQ(out.compare(0, 6, "before"), 0);
  return std::string(out.data() + 6, out.size() - 6);
}

static void test_wifi_history() {
  CHECK(wifi_cause(200) == WifiCause::SIGNAL);  // beacon timeout
  CHECK(wifi_cause(3) == WifiCause::ROUTER);    // deauth from the router
  CHECK(wifi_cause(206) == WifiCause::ROUTER);  // the router restarted
  CHECK(wifi_cause(15) == WifiCause::PASSWORD);
  CHECK(wifi_cause(207) == WifiCause::ROAM);
  CHECK(wifi_cause(8) == WifiCause::PANEL);
  CHECK(wifi_cause(1) == WifiCause::OTHER);
  CHECK_EQ(std::string(wifi_cause_key(WifiCause::PASSWORD)), std::string("password"));

  static int8_t rssi[kWifiMinutes];
  static WifiDrop drops[kWifiDrops];

  // No buffers (no PSRAM): no history, only the total.
  WifiHistory none;
  none.sample(0, true, -60);
  none.up(0);
  none.down(10, WifiCause::SIGNAL);
  none.up(15);
  CHECK_EQ(wifi_text(none, 20, true, -60), std::string("{\"rssi\":-60,\"step\":300,\"hist\":[],\"weak\":false,"
                                                 "\"drops\":1,\"day\":0,\"causes\":{}}"));

  // A panel that drops all the time still answers whole JSON.
  {
    static int8_t r2[kWifiMinutes];
    static WifiDrop d2[kWifiDrops];
    WifiHistory flap;
    flap.attach(r2, d2);
    for (uint32_t i = 0; i < 1000000; i++) {
      flap.up(i * 2);
      flap.down(i * 2 + 1, WifiCause::OTHER);
    }
    std::string fj = wifi_text(flap, 2000000, false, -127);
    CHECK(fj.find("\"weak\":false,\"drops\":1000000,\"day\":64,\"causes\":{\"other\":64},\"last\":\"other\",\"last_ago\":1}") !=
          std::string::npos);
    CHECK(fj.back() == '}');
  }

  // A minute keeps the mean of its readings; a minute off Wi-Fi keeps 0.
  WifiHistory h;
  h.attach(rssi, drops);
  h.up(0);
  h.sample(0, true, -60);
  h.sample(10, true, -62);
  h.sample(20, true, -65);
  CHECK_EQ(h.minutes(), 0u);
  h.sample(60, false, -127);
  CHECK_EQ(h.minutes(), 1u);
  CHECK_EQ((int) rssi[0], -62);
  h.sample(120, true, -70);
  CHECK_EQ((int) rssi[1], 0);
  CHECK_EQ(wifi_text(h, 130, false, -127), std::string("{\"step\":300,\"hist\":[-62],\"weak\":false,"
                                                  "\"drops\":0,\"day\":0,\"causes\":{}}"));

  // A loop that stalled past several minutes fills them in as off Wi-Fi.
  h.sample(400, true, -70);
  CHECK_EQ(h.minutes(), 6u);
  CHECK_EQ((int) rssi[2], -70);
  CHECK_EQ((int) rssi[3], 0);
  // Points end at the newest minute: [-62] then [off, -70, off, off, off]
  CHECK(wifi_text(h, 400, true, -70).find("\"hist\":[-62,-70]") != std::string::npos);

  // Drops: the cause, how long it lasted, and the panel leaving on purpose
  // or a roam not counted as trouble.
  h.down(1000, WifiCause::SIGNAL);
  std::string j = wifi_text(h, 1010, false, -127);
  CHECK(j.find("\"drops\":1,\"day\":1,\"causes\":{\"signal\":1},\"last\":\"signal\",\"last_ago\":10}") !=
        std::string::npos);
  h.up(1042);
  CHECK(wifi_text(h, 1100, true, -60).find("\"last_ago\":100,\"last_down\":42}") != std::string::npos);
  h.up(1050);  // already up
  CHECK(wifi_text(h, 1100, true, -60).find("\"last_down\":42}") != std::string::npos);
  h.down(1200, WifiCause::PANEL);
  h.up(1210);
  h.down(1300, WifiCause::ROAM);
  h.up(1301);
  h.down(1400, WifiCause::ROUTER);
  h.down(1401, WifiCause::SIGNAL);  // already down: the first cause stands
  h.up(1460);
  CHECK_EQ(h.total(), 2u);
  j = wifi_text(h, 1500, true, -60);
  CHECK(j.find("\"drops\":2,\"day\":2,\"causes\":{\"signal\":1,\"router\":1,\"roam\":1},"
               "\"last\":\"router\",\"last_ago\":100,\"last_down\":60}") != std::string::npos);
  // A day later the drops are history: still in the total, out of the day.
  j = wifi_text(h, 1400 + 24 * 3600, true, -60);
  CHECK(j.find("\"drops\":2,\"day\":0,\"causes\":{},\"last\":\"router\"") != std::string::npos);

  // The weak-signal hint: a median under -75 dBm over the last half hour,
  // from at least ten minutes on Wi-Fi.
  WifiHistory w;
  w.attach(rssi, drops);
  uint32_t t = 0;
  // n minutes of one reading each, then a reading-less sample that closes
  // the last of them
  auto run = [&](int n, bool on, int8_t v) {
    for (int m = 0; m < n; m++, t += 60)
      w.sample(t, on, v);
    w.sample(t, false, -127);
  };
  run(9, true, -80);
  CHECK(!w.weak());  // nine minutes so far
  run(1, true, -80);
  CHECK(w.weak());
  run(9, true, -60);
  CHECK(w.weak());  // 10 weak of 19
  run(2, true, -60);
  CHECK(!w.weak());  // 10 weak of 21
  run(30, true, -60);
  CHECK(!w.weak());
  run(25, false, -127);
  run(5, true, -80);
  CHECK(!w.weak());  // five readings in the last half hour: too few to say
  run(30, false, -127);
  CHECK(!w.weak());  // off Wi-Fi: no readings, no hint
  CHECK(wifi_text(w, t, false, -127).find("-80,null,null,null,null,null,null]") != std::string::npos);

  // The ring holds a day: after 25 hours the JSON has 288 points.
  WifiHistory d;
  d.attach(rssi, drops);
  for (uint32_t m = 0; m <= 25 * 60; m++)
    d.sample(m * 60, true, (int8_t) (m < 24 * 60 ? -50 : -77));
  CHECK_EQ(d.minutes(), 25u * 60);
  j = wifi_text(d, 25 * 3600, true, -77);
  size_t points = 1;
  for (char c : j.substr(j.find("\"hist\":["), j.find(']') - j.find("\"hist\":[")))
    if (c == ',')
      points++;
  CHECK_EQ(points, (size_t) (kWifiMinutes / kWifiStep));
  CHECK(j.find(",-77]") != std::string::npos);
  CHECK(d.weak());

  // The longest it gets, at 100 days up: a full day of three-digit readings,
  // every cause, seven-digit counts. The reply makes room for kWifiJsonMax.
  WifiHistory big;
  big.attach(rssi, drops);
  uint32_t s = 100 * 24 * 3600;
  for (uint32_t m = 0; m <= 24 * 60; m++)
    big.sample(s + m * 60, true, -126);
  s += 24 * 3600;
  big.up(s);
  for (uint32_t i = 0; i < 5000000; i++) {
    big.down(s, (WifiCause) (i % kWifiCauses));
    big.up(s + 3000000);
  }
  j = wifi_text(big, s + 1, true, -126);
  CHECK(j.find("\"causes\":{\"signal\":12,\"router\":13,\"password\":13,\"roam\":13,\"other\":13}") !=
        std::string::npos);
  CHECK(j.find("\"drops\":4000000,") != std::string::npos);
  CHECK(j.size() > 1550 && j.size() <= kWifiJsonMax);
}

// The line score at halftime and the final (line_score.h), from the recorded
// single-event documents.
// Football's field strip on the situation row (game_viz.h): its geometry.
static void test_game_viz() {
  // The recorded FIU @ JXST read: FIU (away) has the ball at its own 31,
  // 3rd & 4. ESPN's yardLine 69 counts from the home goal line.
  GameSnapshot g;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_live.json"), Sport::FOOTBALL, 2229, g));
  CHECK_EQ((int) g.yard_line, 69);
  CHECK_EQ((int) g.down, 3);
  CHECK_EQ((int) g.distance, 4);
  CHECK(!g.team_home);
  CHECK_EQ(g.possession, 1);
  // 128 wide, 6 px end zones: the field is columns 6..121 (115 px across).
  FieldStrip f = field_strip(g, 128);
  CHECK(f.valid);
  CHECK_EQ((int) f.ez, 6);
  // FIU's own 31 is 31 yards from the left (its) end zone.
  CHECK_EQ((int) f.ball_x, field_col(31, 128, 6));
  CHECK_EQ(field_col(31, 128, 6), 6 + (31 * 115 + 50) / 100);
  CHECK(f.has_offense);
  CHECK(f.to_right);  // we have it, so we attack the right end zone
  CHECK_EQ((int) f.gain_x, field_col(35, 128, 6));
  CHECK(!f.red_zone);
  // The timeouts left show as the pips under the records, from the snapshot.
  CHECK_EQ((int) g.team_timeouts, 0);  // FIU, away, 0 left
  CHECK_EQ((int) g.opp_timeouts, 1);   // JXST, home, 1 left
  CHECK(!f.text_left);  // the ball is on the left half, so the text goes right
  // The same read from the home side: the ball sits 69 from our end zone,
  // and the offense (them) attacks our end zone on the left.
  GameSnapshot h;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_live.json"), Sport::FOOTBALL, 55, h));
  CHECK(h.team_home);
  CHECK_EQ(h.possession, 2);
  FieldStrip fh = field_strip(h, 128);
  CHECK(fh.valid);
  CHECK_EQ((int) fh.ball_x, field_col(69, 128, 6));
  CHECK(!fh.to_right);
  CHECK_EQ((int) fh.gain_x, field_col(65, 128, 6));
  CHECK(fh.text_left);
  CHECK_EQ((int) h.team_timeouts, 1);
  CHECK_EQ((int) h.opp_timeouts, 0);
  // DEL @ WKU on 2026-10-27 (trimmed from a live read): WKU, home, has the
  // ball, 4th & 11 at the DEL 45 (ESPN yardLine 55, 55 from WKU's goal line);
  // Delaware is 94.8% to win with 3 timeouts to WKU's 2.
  GameSnapshot del;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_live_field.json"), Sport::FOOTBALL, 48, del));
  CHECK_EQ((int) del.yard_line, 55);
  CHECK_EQ((int) del.down, 4);
  CHECK_EQ((int) del.distance, 11);
  CHECK_EQ((int) del.team_win_pct, 95);
  CHECK_EQ(del.possession, 2);
  FieldStrip fd = field_strip(del, 128);
  CHECK(fd.valid);
  CHECK_EQ((int) fd.ball_x, field_col(45, 128, 6));  // 45 from Delaware's end zone on the left
  CHECK(!fd.to_right);                                // WKU drives at it
  CHECK_EQ((int) fd.gain_x, field_col(34, 128, 6));
  CHECK_EQ((int) del.team_timeouts, 3);
  CHECK_EQ((int) del.opp_timeouts, 2);
  GameSnapshot wku;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_live_field.json"), Sport::FOOTBALL, 98, wku));
  CHECK_EQ((int) wku.team_win_pct, 5);
  CHECK_EQ(wku.possession, 1);
  FieldStrip fw = field_strip(wku, 128);
  CHECK_EQ((int) fw.ball_x, field_col(55, 128, 6));
  CHECK(fw.to_right);
  CHECK_EQ((int) fw.gain_x, field_col(66, 128, 6));
  // Goal to go: the line to gain is the goal line, so no column of its own.
  GameSnapshot gl = g;
  gl.yard_line = 100 - 96;  // FIU at the JXST 4
  gl.distance = 4;
  gl.is_red_zone = true;
  FieldStrip fg = field_strip(gl, 128);
  CHECK(fg.valid);
  CHECK_EQ((int) fg.gain_x, -1);
  CHECK(fg.red_zone);
  // The whole last 20 yards, not only the 4 to go: at the 1 that was a column or two.
  CHECK_EQ((int) fg.red_from, field_col(80, 128, 6));
  CHECK_EQ((int) fg.red_to, 121);
  CHECK(fg.red_to - fg.red_from + 1 >= 20);
  CHECK_EQ((int) fg.ball_x, field_col(96, 128, 6));
  CHECK(fg.text_left);
  // At the goal line the marker still fits inside the field.
  gl.yard_line = 0;
  fg = field_strip(gl, 128);
  CHECK(fg.valid);
  CHECK_EQ((int) fg.ball_x, 120);
  CHECK_EQ((int) fg.red_from, field_col(80, 128, 6));
  // Driving left, the zone is the 20 to our goal line.
  GameSnapshot hl = gl;
  hl.yard_line = 4;
  hl.possession = 2;
  FieldStrip fl = field_strip(hl, 128);
  CHECK(fl.red_zone);
  CHECK(!fl.to_right);
  CHECK_EQ((int) fl.red_from, 6);
  CHECK_EQ((int) fl.red_to, field_col(20, 128, 6));
  // Nobody has the ball (between plays after a score): no tip, no line, no red zone.
  GameSnapshot np = g;
  np.possession = 0;
  np.is_red_zone = true;
  FieldStrip fn = field_strip(np, 128);
  CHECK(fn.valid);
  CHECK(!fn.has_offense);
  CHECK_EQ((int) fn.gain_x, -1);
  CHECK(!fn.red_zone);
  // The row's text sits in the clear part of the strip: between an end zone
  // and the nearest marker (ball, tip, line to gain), one column clear of it.
  {
    // Every marker column of a strip, to check the text span against.
    auto clear = [](const FieldStrip &s) {
      int lo = s.ball_x, hi = s.ball_x + 1;
      if (s.has_offense) {
        if (s.to_right)
          hi = s.ball_x + 2;
        else
          lo = s.ball_x - 1;
      }
      if (s.gain_x >= 0) {
        lo = std::min(lo, (int) s.gain_x);
        hi = std::max(hi, (int) s.gain_x);
      }
      const int x0 = s.text_x, x1 = s.text_x + s.text_w - 1;
      if (s.text_w == 0)
        return true;
      if (x0 < s.ez + 2 || x1 > 128 - s.ez - 3)
        return false;
      return x1 < lo - 1 || x0 > hi + 1;
    };
    // FIU at its 31, 3rd & 4 driving right: the text goes right of the line to gain.
    CHECK(clear(f));
    CHECK_EQ((int) f.text_x, f.gain_x + 2);
    CHECK_EQ((int) f.text_w, 128 - 6 - 3 - (f.gain_x + 2) + 1);
    // JXST driving left from the FIU 31: left of the line to gain, up to it.
    CHECK(clear(fh));
    CHECK_EQ((int) fh.text_x, 8);
    CHECK_EQ((int) fh.text_w, fh.gain_x - 2 - 8 + 1);
    // The Miami at Notre Dame read from the mockup: ND, home, at its own 38,
    // 2nd & 17 driving right, so the line to gain sits at the 55, across
    // midfield on the half the text used to take. The text now ends short
    // of the line, or takes the left side when that is roomier.
    GameSnapshot nd = g;
    nd.team_home = true;
    nd.possession = 1;
    nd.yard_line = 38;
    nd.distance = 17;
    nd.is_red_zone = false;
    FieldStrip fnd = field_strip(nd, 128);
    CHECK(fnd.valid);
    CHECK_EQ((int) fnd.gain_x, field_col(55, 128, 6));
    CHECK(fnd.gain_x >= 64);  // across midfield
    CHECK(clear(fnd));
    CHECK(!fnd.text_left);  // right of the line to gain: 128 - 9 - 2 - col(55) px, the most room
    CHECK_EQ((int) fnd.text_x, fnd.gain_x + 2);
    // Every ball spot and distance, both ways: never across a marker, and
    // always the roomier side.
    int fails = 0;
    for (int yl = 1; yl <= 99; yl++)
      for (int dist = 1; dist <= 25; dist++)
        for (int poss = 0; poss <= 2; poss++) {
          GameSnapshot t = g;
          t.team_home = true;
          t.yard_line = (uint8_t) yl;
          t.distance = (uint8_t) dist;
          t.possession = poss;
          t.is_red_zone = false;
          FieldStrip ft = field_strip(t, 128);
          if (!ft.valid || !clear(ft) || ft.text_w < 20)
            fails++;
        }
    CHECK_EQ(fails, 0);
    // The ball near midfield driving left, the line to gain 25 yards back:
    // the roomier side wins, here the right, past the ball.
    GameSnapshot mid = nd;
    mid.yard_line = 52;
    mid.possession = 2;
    mid.distance = 25;
    FieldStrip fm = field_strip(mid, 128);
    CHECK(clear(fm));
    CHECK(!fm.text_left);
    CHECK_EQ((int) fm.text_x, fm.ball_x + 3);  // the ball is two columns, then one clear
  }
  // Nothing without a yard line, before the start, in another sport, or on a
  // board too narrow for it.
  GameSnapshot none = g;
  none.yard_line = 255;
  CHECK(!field_strip(none, 128).valid);
  none = g;
  none.state = GameState::PRE;
  CHECK(!field_strip(none, 128).valid);
  none = g;
  none.sport = Sport::BASKETBALL;
  CHECK(!field_strip(none, 128).valid);
  // A document with no situation, or out-of-range numbers, leaves the defaults.
  GameSnapshot pre;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_pre.json"), Sport::FOOTBALL, 6, pre) || true);
  CHECK_EQ((int) pre.yard_line, 255);
  CHECK_EQ((int) pre.down, 0);
  CHECK_EQ((int) pre.distance, 0);

}

// When the win chance shows (row_text.h WinSwing): the first number, a
// football score or turnover, or a move of 10 or more at most every 3 minutes.
static void test_win_swing() {
  GameSnapshot g;
  g.valid = true;
  g.state = GameState::IN;
  g.sport = Sport::FOOTBALL;
  g.event_id = "401";
  g.team_win_pct = 51;
  g.play_type = "Rush";
  WinSwing w;
  const uint32_t s = 1000, m = 60 * 1000;
  CHECK(w.read(g, 0));                  // the game's first number shows
  CHECK_EQ(std::string(w.began), std::string("first"));
  CHECK(w.read(g, 20 * s));             // for the length of one showing
  CHECK(w.began == nullptr);            // a read inside it begins nothing
  CHECK(!w.read(g, 30 * s));            // then goes away
  g.team_win_pct = 58;
  CHECK(!w.read(g, 2 * m));             // 7 points is no swing
  g.team_win_pct = 62;
  CHECK(w.read(g, 4 * m));              // 11 points since it showed, 3 minutes on: shows
  CHECK_EQ(w.shown, 62);
  g.team_win_pct = 40;
  CHECK(!w.read(g, 5 * m));             // a 22-point move inside 3 minutes waits (window over)
  CHECK(w.read(g, 7 * m + 1));          // and shows once the 3 minutes are up
  // A touchdown or field goal shows it at once, gap or not, with the
  // number from the same play.
  g.play_type = "Passing Touchdown";
  g.last_play = "J.Daniels pass to T.McLaurin for 22 yds, TOUCHDOWN";
  g.play_value = 6;
  g.team_score = 7;
  CHECK(w.read(g, 7 * m + 40 * s));
  CHECK_EQ(std::string(w.began), std::string("score"));
  CHECK(w.ticker);
  // The ticker keeps it after the row's turn, until the next play.
  CHECK(!w.read(g, 8 * m + 10 * s));
  CHECK(w.ticker);
  // The extra point is the same score: no second showing, and the ticker
  // lets go. ESPN can send it as the touchdown play again, with new text and
  // the try's point in the score.
  g.last_play = "J.Daniels pass to T.McLaurin for 22 yds, TOUCHDOWN (J.Moody kick)";
  g.play_value = 7;
  g.team_score = 8;
  CHECK(!w.read(g, 8 * m + 30 * s));
  g.play_type = "Extra Point Good";
  g.last_play = "J.Moody extra point is GOOD";
  g.play_value = 1;
  CHECK(!w.read(g, 8 * m + 50 * s));
  CHECK(!w.ticker);
  // If ESPN's score lagged the touchdown, the try still adds up to a new 7
  // points; the 2 minutes after a score showing hold it off.
  {
    WinSwing lag = w;
    lag.scored_at = 0;  // the touchdown's read still had the old score
    GameSnapshot t = g;
    t.play_type = "Passing Touchdown";
    t.last_play = "J.Daniels pass to T.McLaurin for 22 yds, TOUCHDOWN (J.Moody kick) again";
    t.play_value = 7;
    CHECK(!lag.read(t, 8 * m + 55 * s));
  }
  // A field goal after it is a new score.
  g.play_type = "Field Goal Good";
  g.last_play = "J.Moody 41 yd FG GOOD";
  g.play_value = 3;
  g.team_score = 11;
  CHECK(w.read(g, 9 * m + 45 * s));
  CHECK_EQ(std::string(w.began), std::string("score"));
  // A turnover too, once per play: NFL and college names.
  g.play_type = "Pass Interception Return";
  g.last_play = "J.Daniels pass intended for T.McLaurin INTERCEPTED by D.Banks";
  g.play_value = 0;
  CHECK(w.read(g, 10 * m + 30 * s));
  CHECK_EQ(std::string(w.began), std::string("turnover"));
  CHECK(!w.read(g, 11 * m));    // the same last play again is no news
  CHECK(w.ticker);
  g.play_type = "Rush";
  g.last_play = "B.Robinson run for 4 yds";
  CHECK(!w.read(g, 11 * m + 30 * s));
  CHECK(!w.ticker);
  // Redraws of a read change nothing.
  CHECK(!w.read(g, 11 * m + 30 * s));
  CHECK(WinSwing::turnover_play("Sack Opp Fumble Recovery"));
  CHECK(WinSwing::turnover_play("Fumble Recovery (Opponent)"));
  CHECK(!WinSwing::turnover_play("Fumble Recovery (Own)"));
  CHECK(!WinSwing::turnover_play("Sack"));
  // Basketball scores all the time: only a swing shows it.
  GameSnapshot b = g;
  b.sport = Sport::BASKETBALL;
  b.event_id = "402";
  b.team_win_pct = 55;
  WinSwing wb;
  CHECK(wb.read(b, 0));
  b.play_type = "Pullup Jump Shot";
  b.last_play = "A.Edwards makes 26-foot three point jumper";
  b.play_value = 3;
  CHECK(!wb.read(b, 40 * s));
  b.last_play = "R.Gobert makes two foot dunk";
  b.play_value = 2;
  CHECK(!wb.read(b, 5 * m));
  b.team_win_pct = 70;
  CHECK(wb.read(b, 6 * m));
  // No number, nothing; another game starts over.
  g.team_win_pct = -1;
  CHECK(!w.read(g, 12 * m));
  g.event_id = "403";
  g.team_win_pct = 80;
  CHECK(w.read(g, 12 * m + s));
  // The ticker leaves the win chance out between showings.
  GameSnapshot sc = g;
  sc.short_detail = "4:04 - 1st";
  TickerOptions due, quiet;
  due.clock = quiet.clock = false;
  due.down_distance = quiet.down_distance = false;
  due.last_play = quiet.last_play = false;
  quiet.win_due = false;
  CHECK(status_text(sc, due, "").find("to win") != std::string::npos);
  CHECK(status_text(sc, quiet, "").find("to win") == std::string::npos);
}

// The situation row's text lines (row_text.h), from the recorded reads.
static void test_row_text() {
  RowOptions on;
  // Football, FIU @ JXST: 3rd & 4, then JXST's win chance in its color.
  GameSnapshot fb;
  CHECK(parse_event_str(slurp("fixtures/event_ncaa_live.json"), Sport::FOOTBALL, 2229, fb));
  RowLines r = row_lines(fb, on, true);
  CHECK_EQ((int) r.n, 2);
  CHECK_EQ(r.line[0].form(0), std::string("3rd & 4"));
  CHECK_EQ((int) r.line[0].secs, 8);
  // Shorter forms for a narrow clear span: no spaces, then no ordinal.
  CHECK_EQ(r.line[0].form(1), std::string("3rd&4"));
  CHECK_EQ(r.line[0].form(2), std::string("3&4"));
  CHECK_EQ(r.line[0].form(3), std::string(""));
  {
    GameSnapshot goal = fb;
    goal.short_down_distance = "2nd & Goal";
    RowLines rg = row_lines(goal, on, true);
    CHECK_EQ(rg.line[0].form(1), std::string("2nd&Goal"));
    CHECK_EQ(rg.line[0].form(2), std::string("2&Goal"));
    GameSnapshot odd = fb;
    odd.short_down_distance = "Kickoff";
    CHECK_EQ(row_lines(odd, on, true).line[0].form(1), std::string(""));
  }
  CHECK_EQ(r.line[0].rgb, (uint32_t) 0xFFFFFF);
  CHECK_EQ(r.line[1].form(0), std::string("JXST 96% to win"));
  CHECK_EQ(r.line[1].form(1), std::string("JXST 96% win"));
  CHECK_EQ(r.line[1].form(2), std::string("JXST 96%"));
  CHECK_EQ(r.line[1].rgb, (uint32_t) 0xFFFFFF);  // white, like the down
  CHECK_EQ(row_news(fb), std::string("3rd & 4"));
  // The switch off leaves the down alone; halftime leaves nothing.
  RowOptions off;
  off.win_chance = false;
  CHECK_EQ((int) row_lines(fb, off, true).n, 1);
  CHECK_EQ((int) row_lines(fb, on, false).n, 0);
  // The red zone turns the down red.
  GameSnapshot rz = fb;
  rz.is_red_zone = true;
  CHECK_EQ(row_lines(rz, on, true).line[0].rgb, (uint32_t) 0xFF3030);
  // Not live, nothing.
  GameSnapshot post = fb;
  post.state = GameState::POST;
  CHECK_EQ((int) row_lines(post, on, true).n, 0);

  // Basketball, IND 74 MIN 73 in the 3rd, as IND. Its two rows are
  // test_story_rows; the ticker here is a single panel's, and what the app
  // and Home Assistant read.
  GameSnapshot g = hoops_event("fixtures/event_nba_live.json", kPacers);
  CHECK_EQ(g.nba.team_scorer, std::string("Nesmith 19"));
  CHECK_EQ(g.nba.opp_scorer, std::string("Edwards 19"));
  CHECK_EQ((int) row_lines(g, on, true).n, 0);
  GameSnapshot reb = g;
  reb.play_value = 0;
  reb.play_athlete = "R. Gobert";
  reb.play_type = "Defensive Rebound";
  // A college miss comes with the points it was worth: still no basket.
  {
    std::string json = slurp("fixtures/event_nba_live.json");
    const size_t at = json.find("makes ");
    CHECK(at != std::string::npos);
    json.replace(at, 6, "misses ");
    GameSnapshot miss;
    CHECK(parse_event_str(json, Sport::BASKETBALL, kPacers, miss, root_id(json)));
    CHECK(miss.last_play.find("misses ") != std::string::npos);
    CHECK_EQ((int) miss.play_value, 0);
  }
  GameSnapshot to = reb;
  to.last_play = "Official TV Timeout";
  to.play_team = 0;
  TickerOptions tick;
  tick.clock = false;
  CHECK(status_text(to, tick, "").find("Official TV Timeout") != std::string::npos);
  // Not on a wide board, where the stopped clock says it; nor the clock,
  // which has its own row, nor the records, which are under the logos: the
  // team stats, ours first.
  tick.row_timeout = true;
  CHECK_EQ(status_text(to, tick, ""), std::string("FG IND 55%, MIN 53% | 3PT IND 9/21, MIN 14/23 | Rebounds IND 17, MIN 24"));
  GameSnapshot bare = to;
  bare.nba.team_box.has = false;
  CHECK(status_text(bare, tick, "").find(espn::detail::records_line(bare)) == std::string::npos);
  CHECK(!espn::detail::records_line(to).empty());
  // A player checking in isn't news: the last play worth reading stays.
  GameSnapshot sub = reb;
  sub.play_type = "Substitution";
  sub.last_play = "Daisean Williford subbing in for Florida A&M";
  CHECK(basketball_junk_play(sub));
  CHECK(status_text(sub, tick, "").find("subbing") == std::string::npos);
  tick.held_play = "Diego Roman makes layup";
  CHECK_EQ(status_text(sub, tick, ""), std::string("Diego Roman makes layup"));
  tick.held_play = nullptr;
  RowHold plays;
  plays.read(g);
  std::string kept = plays.play;
  CHECK(!kept.empty());
  plays.read(sub);
  plays.read(to);
  CHECK_EQ(plays.play, kept);
  CHECK(plays.timeout);
  // Substitutions in the timeout leave the break's stats up; a play ends it.
  tick.held_play = plays.play.c_str();
  tick.held_break = true;
  CHECK_EQ(status_text(sub, tick, ""), std::string("FG IND 55%, MIN 53% | 3PT IND 9/21, MIN 14/23 | Rebounds IND 17, MIN 24"));
  plays.read(sub);
  CHECK(plays.timeout);
  plays.read(g);
  CHECK(!plays.timeout);
  tick.held_break = false;
  // ESPN's dead ball rebound is no news either.
  GameSnapshot dead = reb;
  dead.play_type = "Dead Ball Rebound";
  dead.last_play = "IND dead ball team rebound";
  CHECK(basketball_junk_play(dead));
  // A held play keeps its own team: a turnover by MIN, then Indiana checks a
  // player in, then a substitution with no team.
  GameSnapshot held_tov = reb;
  held_tov.last_play = "team  shot clock turnover";
  held_tov.play_type = "Turnover";
  held_tov.play_team = kWolves;
  RowHold whose;
  whose.read(held_tov);
  GameSnapshot sub2 = sub;
  sub2.play_team = kPacers;
  whose.read(sub2);
  tick.held_play = whose.play.c_str();
  CHECK_EQ(status_text(sub2, tick, ""), std::string("MIN shot clock turnover"));
  sub2.play_team = 0;
  whose.read(sub2);
  CHECK_EQ(status_text(sub2, tick, ""), std::string("MIN shot clock turnover"));
  tick.held_play = nullptr;
  // With Last play off the ticker is ESPN's short status, except in a
  // timeout, which it would otherwise repeat.
  TickerOptions quiet_tick;
  quiet_tick.clock = quiet_tick.last_play = false;
  quiet_tick.row_timeout = true;
  CHECK_EQ(status_text(reb, quiet_tick, ""), reb.short_detail);
  CHECK_EQ(status_text(to, quiet_tick, ""), std::string("FG IND 55%, MIN 53% | 3PT IND 9/21, MIN 14/23 | Rebounds IND 17, MIN 24"));
  // ESPN sent no stats: the network and the arena, then just the records.
  GameSnapshot nost = to;
  nost.nba.team_box.has = nost.nba.opp_box.has = false;
  nost.tv = "ESPN";
  nost.venue = "Gainbridge Fieldhouse";
  CHECK_EQ(status_text(nost, quiet_tick, ""), std::string("ESPN | Gainbridge Fieldhouse"));
  nost.tv.clear();
  nost.venue.clear();
  CHECK_EQ(status_text(nost, quiet_tick, ""), espn::detail::records_line(nost));
  // Another game starts the hold over.
  GameSnapshot other = sub;
  other.event_id = "999";
  plays.read(other);
  CHECK_EQ(plays.play, std::string(""));
  // "team  turnover" says whose.
  GameSnapshot tov = reb;
  tov.last_play = "team  turnover";
  tov.play_type = "Turnover";
  tov.play_team = kWolves;
  CHECK_EQ(status_text(tov, tick, ""), std::string("MIN turnover"));
  tov.last_play = "Foul on Antonio Baker Jr..";
  CHECK_EQ(status_text(tov, tick, ""), std::string("Foul on Antonio Baker Jr."));
  tov.last_play = "Mihailo Stijovic bad pass\nturnover";
  CHECK_EQ(status_text(tov, tick, ""), std::string("Mihailo Stijovic bad pass turnover"));
  // A basket is still the ticker's.
  CHECK(status_text(g, tick, "").find("McDaniels") != std::string::npos);
  // Football's win chance: in the ticker on a single panel, on the row only
  // on a wide board.
  TickerOptions ft_tick;
  ft_tick.clock = false;
  CHECK(status_text(fb, ft_tick, "").find("JXST 96% to win") != std::string::npos);
  ft_tick.row_win = true;
  CHECK(status_text(fb, ft_tick, "").find("% to win") == std::string::npos);
  // Nor the down and distance, which the strip (or the row's text) shows;
  // the play itself stays.
  CHECK(!fb.down_distance.empty());
  CHECK(status_text(fb, ft_tick, "").find(fb.down_distance) != std::string::npos);
  ft_tick.row_down = true;
  CHECK(status_text(fb, ft_tick, "").find(fb.down_distance) == std::string::npos);
  if (!fb.last_play.empty())
    CHECK(status_text(fb, ft_tick, "").find(fb.last_play.substr(0, 10)) != std::string::npos);
  // At halftime only the series is left, and only in the playoffs.
  CHECK_EQ((int) row_lines(g, on, false).n, 0);
  GameSnapshot po = g;
  po.nba.team_wins = 2;
  po.nba.opp_wins = 1;
  RowLines half = row_lines(po, on, false);
  CHECK_EQ((int) half.n, 1);
  CHECK_EQ(half.line[0].form(0), std::string("IND lead 2-1"));
  // A pregame document's leaders are the season's: no scorers from it.
  GameSnapshot pre = hoops_event("fixtures/event_nba_pre_leaders.json", 14);  // MIA at CHA
  CHECK_EQ(pre.nba.team_scorer, std::string(""));

  // Soccer keeps its latest goal as its one line.
  GameSnapshot sc = soccer_event("fixtures/event_soccer_halftime.json", kVasco);
  RowLines so = row_lines(sc, on, false);
  CHECK_EQ((int) so.n, 1);
  CHECK_EQ(so.line[0].form(0), std::string("28' Lescano"));

}

// The game's story (story.h): what the reads prove and nothing else.
static GameSnapshot story_read(int period, const char *clock, int us, int them, int reg = 2) {
  GameSnapshot g;
  g.valid = true;
  g.sport = Sport::BASKETBALL;
  g.state = GameState::IN;
  g.event_id = "401929421";
  g.team_abbr = "USA";
  g.opp_abbr = "FAMU";
  g.team_id = 6;
  g.opp_id = 50;
  g.period = period;
  g.display_clock = clock;
  g.team_score = us;
  g.opp_score = them;
  g.nba.regulation = reg;
  return g;
}

static bool story_says(const Story &st, const GameSnapshot &g, const char *text) {
  for (int i = 0; i < st.count(g); i++)
    if ((st.line(i).side == 1 ? "USA " : st.line(i).side == 2 ? "FAMU " : "") + std::string(st.line(i).text) == text)
      return true;
  return false;
}

#if LEAGUE_GLEAGUE()
// An overtime with no clock (test_gleague): the rows tell its runs and
// droughts and never say how long is left or when a basket was.
static void test_story_no_clock() {
  Story st;
  uint32_t ms = 1000;
  auto read = [&](const char *clock, int away, int home) {
    GameSnapshot g = gleague_overtime(clock, away, home);
    st.read(g, ms += 11000);
    for (int i = 0; i < st.count(g); i++)
      CHECK(strstr(st.line(i).text, " left") == nullptr && strstr(st.line(i).detail, "since") == nullptr);
    return g;
  };
  read("1:39:00", 115, 115);
  read("1:38:50", 115, 117);
  read("1:38:20", 117, 117);
  read("1:37:50", 119, 117);
  GameSnapshot g = read("1:36:50", 121, 117);
  CHECK(story_says(st, g, "USA on a 6-0 run"));
  CHECK(story_says(st, g, "FAMU scoreless 2:00"));
}
#endif

static void test_story() {
  auto read = [](Story &st, int p, const char *clock, int us, int them, uint32_t ms) {
    GameSnapshot g = story_read(p, clock, us, them);
    st.read(g, ms);
    return g;
  };
  // Watched from the tip: a run, the drought behind it, the biggest lead.
  {
    Story st;
    read(st, 1, "20:00", 0, 0, 1000);
    CHECK(st.whole_game());
    read(st, 1, "19:30", 2, 0, 11000);
    read(st, 1, "19:00", 2, 2, 21000);
    read(st, 1, "18:30", 5, 2, 31000);
    read(st, 1, "18:00", 7, 2, 41000);
    GameSnapshot g = read(st, 1, "17:30", 8, 2, 51000);
    CHECK(story_says(st, g, "USA on a 6-0 run"));
    g = read(st, 1, "17:00", 12, 2, 61000);
    CHECK(story_says(st, g, "USA on a 10-0 run"));
    // 2:00 since FAMU's basket at 19:00.
    CHECK(story_says(st, g, "FAMU scoreless 2:00"));
    uint32_t news = st.news();
    // The run ends, by name.
    GameSnapshot end = story_read(1, "16:50", 12, 4);
    end.play_value = 2;
    end.play_team = 50;
    end.play_athlete = "D. Williford";
    end.last_play = "Daisean Williford makes 2-foot driving layup";
    st.read(end, 71000);
    CHECK(story_says(st, end, "FAMU Williford ends run"));
    CHECK_EQ(std::string(st.line(0).detail), std::string("Driving layup"));
    CHECK(st.news() != news);
    // Two baskets between reads: whose was first isn't known, so no name.
    {
      Story two;
      read(two, 1, "20:00", 0, 0, 1000);
      read(two, 1, "19:00", 7, 0, 11000);
      GameSnapshot g2 = story_read(1, "18:40", 7, 3);
      g2.play_value = 2;
      g2.play_team = 50;
      g2.play_athlete = "A. Parker";
      g2.last_play = "Arquevius Parker makes layup";
      two.read(g2, 21000);
      CHECK(story_says(two, g2, "FAMU ends a 7-0 run"));
    }
    CHECK(!story_says(st, end, "USA on a 10-0 run"));
    // A redraw of the same read changes nothing.
    news = st.news();
    st.read(end, 72000);
    CHECK_EQ(st.news(), news);
    // Another game has no lines here.
    GameSnapshot other = end;
    other.event_id = "1";
    CHECK_EQ(st.count(other), 0);
  }
  // Joined late: the run is fine, nothing is said of the whole game.
  {
    Story st;
    read(st, 1, "8:00", 54, 34, 1000);
    CHECK(!st.whole_game());
    read(st, 1, "7:30", 56, 34, 11000);
    read(st, 1, "7:00", 58, 34, 21000);
    GameSnapshot g = read(st, 1, "5:30", 60, 34, 31000);
    CHECK(story_says(st, g, "USA on a 6-0 run"));
    for (int i = 0; i < st.count(g); i++) {
      CHECK(st.line(i).kind != StoryKind::NEVER_LED);
      CHECK(st.line(i).kind != StoryKind::BIG_LEAD);
      CHECK(st.line(i).kind != StoryKind::COMEBACK);
      // FAMU's drought began before the panel looked, so it isn't counted.
      CHECK(st.line(i).kind != StoryKind::DROUGHT);
    }
  }
  // "Never led" allows for the worst order between two reads: down 2, both
  // sides scored, so FAMU may have led for a moment.
  {
    Story st;
    read(st, 1, "20:00", 0, 0, 1000);
    read(st, 1, "19:00", 4, 0, 11000);
    read(st, 1, "18:00", 4, 2, 21000);
    GameSnapshot g = read(st, 2, "19:50", 7, 5, 31000);
    for (int i = 0; i < st.count(g); i++)
      CHECK(st.line(i).kind != StoryKind::NEVER_LED);
  }
  {
    Story st;
    read(st, 1, "20:00", 0, 0, 1000);
    read(st, 1, "19:20", 4, 0, 11000);
    read(st, 1, "18:40", 4, 2, 21000);
    for (int left = 18, i = 0; left > 0; left--, i++) {
      char c[8];
      snprintf(c, sizeof(c), "%d:00", left);
      read(st, 1, c, 4 + i, 2 + i, 31000 + i * 1000);
      snprintf(c, sizeof(c), "%d:30", left - 1);
      read(st, 1, c, 5 + i, 2 + i, 31500 + i * 1000);
    }
    GameSnapshot g = read(st, 2, "19:50", 22, 19, 90000);
    CHECK(story_says(st, g, "FAMU has never led"));
  }
  // Ten-minute quarters: the break isn't time without a basket.
  {
    Story st;
    GameSnapshot a = story_read(1, "0:20", 20, 18, 4);
    st.read(a, 1000);
    a = story_read(1, "0:10", 22, 18, 4);
    st.read(a, 11000);
    a = story_read(2, "9:50", 22, 18, 4);
    st.read(a, 21000);
    for (int i = 0; i < st.count(a); i++)
      CHECK(st.line(i).kind != StoryKind::DROUGHT);
  }
  // An old copy of the document passes; a correction that stays starts over.
  {
    Story st;
    read(st, 1, "20:00", 0, 0, 1000);
    read(st, 1, "19:00", 3, 0, 11000);
    read(st, 1, "19:20", 0, 0, 21000);
    read(st, 1, "18:50", 3, 0, 31000);
    CHECK(st.whole_game());
    read(st, 1, "18:40", 3, 2, 41000);
    read(st, 1, "18:40", 2, 2, 51000);
    read(st, 1, "18:40", 2, 2, 145000);
    CHECK(!st.whole_game());
  }
  // Away too long (another game on the board): start over.
  {
    Story st;
    read(st, 1, "20:00", 0, 0, 1000);
    read(st, 1, "12:00", 18, 10, 500000);
    CHECK(!st.whole_game());
  }
  // The lead changes, and the end of a close one.
  {
    Story st;
    read(st, 2, "2:00", 60, 61, 1000);
    GameSnapshot g = read(st, 2, "1:40", 62, 61, 11000);
    CHECK(story_says(st, g, "USA takes the lead"));
    // Not the score again: since when, and how far behind they were.
    g = read(st, 2, "0:50", 62, 61, 61000);
    CHECK(!story_says(st, g, "USA up 1"));
    CHECK(story_says(st, g, "USA ahead since 1:40"));
    for (int i = 0; i < st.count(g); i++)
      if (st.line(i).kind == StoryKind::CLOSE)
        CHECK_EQ(std::string(st.line(i).detail), std::string("Were down 1"));
    // Tied in between: ahead since the new lead.
    g = read(st, 2, "0:40", 62, 62, 71000);
    for (int i = 0; i < st.count(g); i++)
      CHECK(st.line(i).kind != StoryKind::CLOSE);
    g = read(st, 2, "0:30", 64, 62, 81000);
    CHECK(story_says(st, g, "USA ahead since 0:30"));
    // Both scored between two reads: they could have been tied. Nothing.
    g = read(st, 2, "0:20", 66, 65, 91000);
    for (int i = 0; i < st.count(g); i++)
      CHECK(st.line(i).kind != StoryKind::CLOSE);
    // Nor at the buzzer.
    Story late;
    read(late, 2, "0:30", 60, 61, 1000);
    g = read(late, 2, "0:00", 62, 61, 11000);
    for (int i = 0; i < late.count(g); i++)
      CHECK(late.line(i).kind != StoryKind::CLOSE);
    // Joined with a lead on: since when isn't known.
    Story joined;
    read(joined, 2, "2:30", 62, 61, 1000);
    g = read(joined, 2, "2:00", 62, 61, 11000);
    for (int i = 0; i < joined.count(g); i++)
      CHECK(joined.line(i).kind != StoryKind::CLOSE);
  }
  // The book keeps games apart, and every line fits the row.
  {
    StoryBook book;
    GameSnapshot g = story_read(1, "20:00", 0, 0);
    CHECK(book.find(g) == nullptr);
    book.read(g, 1000);
    for (int i = 1; i <= 5; i++) {
      GameSnapshot x = story_read(1, "20:00", 0, 0);
      x.event_id = std::to_string(i);
      book.read(x, 1000 + i);
    }
    CHECK(book.find(g) == nullptr);  // the oldest gave its place up
    GameSnapshot last = g;
    last.event_id = "5";
    CHECK(book.find(last) != nullptr);
  }
}

// A play as two rows (play_pair.h), from ESPN's own words.
static void test_play_pair() {
  auto says = [](const char *text, int value, int team, const char *what, const char *detail,
                 const char *type = "", const char *athlete = "") {
    GameSnapshot g = story_read(1, "10:00", 10, 8);
    g.play_athlete = athlete;
    g.last_play = text;
    g.play_value = (int8_t) value;
    g.play_team = (uint32_t) team;
    g.play_type = type;
    PlayPair p;
    const bool ok = play_pair(g, p);
    CHECK_EQ(std::string(ok ? p.what : ""), std::string(what));
    CHECK_EQ(std::string(ok ? p.detail : ""), std::string(detail));
    // The NBA's "X blocks Y" comes with the shooter's team: the block is the other side's.
    if (ok)
      CHECK_EQ((int) p.side, (team == 6) != (strstr(text, " blocks ") != nullptr) ? 1 : 2);
    CHECK(strlen(p.detail) <= kRowChars);
  };
  says("Antonio Baker Jr. makes 25-foot three point jumper (Micah Octave assists)", 3, 50, "three",
       "Baker Jr. from 25 feet");
  says("Jayden Cooper makes driving layup (Diego Roman assists)", 2, 6, "driving layup", "Cooper, Roman assist");
  says("Jayden Cooper makes 2-foot layup", 2, 6, "layup", "Cooper");
  says("Jayden Cooper makes 17-foot pullup jump shot", 2, 6, "jumper", "Cooper from 17 feet");
  // A free throw alone says which one it was; the count is the story's.
  says("Jayden Cooper makes free throw 1 of 2", 1, 6, "free throw", "Cooper makes the 1st", "MadeFreeThrow");
  says("Thomas Haugh misses free throw 2 of 3", 1, 6, "free throw", "Haugh misses the 2nd", "MadeFreeThrow");
  says("Zion Williamson makes free throw 1 of 1", 1, 6, "free throw", "Williamson makes it");
  says("Jeremiah Fears misses technical free throw", 0, 6, "free throw", "Fears misses it");
  says("Luka Garza misses free throw flagrant 2 of 2", 0, 6, "free throw", "Garza misses the 2nd");
  says("Anthony Edwards makes alley oop dunk shot (Rudy Gobert assists)", 2, 6, "alley-oop dunk",
       "Edwards, Gobert assist");
  says("Diego Roman Steal.", 0, 6, "steal", "Roman");
  says("Diego Roman Block.", 0, 6, "block", "Roman");
  says("Peyton Law bad pass\nturnover", 0, 50, "turnover", "Law bad pass", "Turnover");
  says("team  shot clock turnover ", 0, 50, "turnover", "Shot clock", "Turnover");
  says("Cooper Flagg bad pass (Christian Braun steals)", 0, 6, "turnover", "Flagg bad pass", "Bad Pass\nTurnover");
  // Before ESPN has the player.
  says("team  makes 24-foot three point jumper", 3, 6, "three", "From 24 feet");
  says("makes tip shot", 2, 6, "tip-in", "");
  // A name too long for "from 25 feet" beside it.
  says("Bartholomew Montgomery-Washington makes 25-foot three point jumper", 3, 6, "three", "Montgomery-Washington");
  says("shot clock turnover ", 0, 50, "turnover", "Shot clock", "Shot Clock Turnover");  // the NBA's, no name
  says("Trendon Watford offensive foul turnover", 0, 6, "turnover", "Watford offensive foul", "Offensive Foul Turnover");
  // Misses: college sends one with the points it was worth, the NBA with 0.
  says("Jace Wright misses layup", 2, 6, "miss", "Wright layup", "LayUpShot");
  says("Antonio Baker Jr. misses 25-foot three point jumper", 3, 50, "miss", "Baker Jr. three", "JumpShot");
  says("Jalen Duren misses 17-foot step back jumpshot", 0, 6, "miss", "Duren jumper");
  says("Ausar Thompson misses 5-foot two point shot", 0, 6, "miss", "Thompson shot");
  says("Gage Mayfield misses dunk", 2, 6, "miss", "Mayfield dunk");
  says("team  misses layup", 2, 6, "miss", "Layup");
  says("team  misses shot", 2, 6, "miss", "");  // seen live 1/1/2027, before ESPN had the player
  says("Bartholomew Montgomery-Washington misses layup", 2, 6, "miss", "Montgomery-Washington");
  // Rebounds: the player ESPN names beside the play, or the team's.
  says("Jaxon Blair Defensive Rebound.", 0, 50, "rebound", "Blair", "Defensive Rebound", "J. Blair");
  says("Rueben Chinyelu Offensive Rebound.", 0, 6, "rebound", "Chinyelu, offensive", "Offensive Rebound", "R. Chinyelu");
  says("Jalen Duren defensive rebound", 0, 6, "rebound", "Duren", "Defensive Rebound", "J. Duren");
  says("Florida A&M Defensive Rebound.", 0, 50, "rebound", "Team", "Defensive Rebound");
  says("Pelicans offensive team rebound", 0, 6, "rebound", "Team, offensive", "Offensive Rebound");
  says("Florida Deadball Team Rebound.", 0, 6, "", "", "Dead Ball Rebound");
  says("IND dead ball team rebound", 0, 6, "", "");
  // Fouls, by the one who fouled.
  says("Foul on Jaxon Blair.", 0, 50, "foul", "Blair", "PersonalFoul");
  says("Foul on Antonio Baker Jr..", 0, 50, "foul", "Baker Jr.", "PersonalFoul");
  says("Technical Foul on Troy Henderson.", 0, 50, "foul", "Henderson, technical", "Technical Foul");
  says("Duncan Robinson personal foul", 0, 6, "foul", "Robinson", "Personal Foul");
  says("Jalen Duren shooting foul", 0, 6, "foul", "Duren, shooting", "Shooting Foul");
  says("Tolu Smith loose ball foul", 0, 6, "foul", "Smith, loose ball", "Loose Ball Foul");
  says("Trendon Watford offensive foul", 0, 6, "foul", "Watford, offensive", "Offensive Foul");
  says("Norman Powell personal take foul", 0, 6, "foul", "Powell", "Personal Take Foul");
  says("Zach Collins flagrant foul type 1", 0, 6, "foul", "Collins, flagrant", "Flagrant Foul Type 1");
  // The NBA's block names both players.
  says("Duncan Robinson blocks Bryce McGowens 's 5-foot fade away jump shot", 0, 50, "block", "Robinson on McGowens");
  // Nothing that can be read for certain, or nothing to read.
  says("Tolu Smith defensive 3-seconds (technical foul)", 0, 6, "", "", "Defensive 3-Seconds Technical");
  says("Derik Queen kicked ball violation", 0, 6, "", "", "Kicked Ball");
  says("Jump Ball won by Florida", 0, 6, "", "", "Jumpball");
  says("Florida Coach's Challenge (Overturned) Florida retains its timeout", 0, 6, "", "");
  says("Official TV Timeout", 0, 0, "", "");
  says("Diego Roman Steal.", 0, 99, "", "");  // neither team's id
  says("Daisean Williford subbing in for Florida A&M", 0, 50, "", "", "Substitution");
}

// Both rows of a line, as "USA on a 7-0 run / 3 of 3 shooting".
static std::string two_rows(const RowLines &r, const GameSnapshot &g, int i) {
  const RowLine &l = r.line[i];
  if (l.side == 3)
    return g.team_abbr + " " + l.form(0) + "  " + g.opp_abbr + " " + l.form(1) + " / " + l.form(2);
  return (l.side == 1 ? g.team_abbr : g.opp_abbr) + " " + l.form(0) + " / " + l.form(1);
}

static bool rows_say(const RowLines &r, const GameSnapshot &g, const char *text) {
  for (int i = 0; i < r.n; i++)
    if (two_rows(r, g, i) == text)
      return true;
  return false;
}

static RowLines story_rows(const GameSnapshot &g, const Story *st, const RowOptions &o) {
  RowLines r;
  fill_story_rows(r, g, st, o);
  for (int i = 0; i < r.n; i++) {
    const RowLine &l = r.line[i];
    CHECK(l.side >= 1 && l.side <= 3);
    // Row 3 is 25 letters at most, row 4 too, and row 4 names no team but
    // the one a play put in front.
    const std::string both = two_rows(r, g, i), more = l.form(l.side == 3 ? 2 : 1);
    CHECK(both.find(" / ") <= 25);
    CHECK(more.size() <= 25);
    if (i != r.play_at) {
      CHECK(more.find(g.team_abbr) == std::string::npos);
      CHECK(more.find(g.opp_abbr) == std::string::npos);
    }
    CHECK(both.find("imeout") == std::string::npos);
  }
  return r;
}

static void test_story_rows() {
  // The name's letters: a dark color brought up, a bright one as it is.
  CHECK_EQ(row_name_rgb(0x00205B), (uint32_t) 0x2864FF);
  CHECK_EQ(row_name_rgb(0xF89728), (uint32_t) 0xF89728);
  CHECK_EQ(row_name_rgb(0), (uint32_t) 0xFFFFFF);
  RowOptions on, off, plays_off;
  off.last_play = off.win_chance = off.win_break = false;
  plays_off.last_play = false;
  GameSnapshot g = hoops_event("fixtures/event_nba_live.json", kPacers);
  Story st;
  st.read(g, 1000);
  RowLines r = story_rows(g, &st, on);
  // During play the rows are the last play's, McDaniels' two for MIN: no
  // scorers and no win chance.
  CHECK_EQ((int) r.n, 1);
  CHECK_EQ((int) r.line[0].side, 2);
  CHECK_EQ((int) r.play_at, 0);
  CHECK_EQ(r.line[0].form(1).substr(0, 9), std::string("McDaniels"));
  // With the Last play switch off they take turns as before.
  r = story_rows(g, &st, plays_off);
  CHECK_EQ((int) r.play_at, 0xFF);
  CHECK(rows_say(r, g, "MIN 56% to win / Edwards 19 pts"));
  CHECK(rows_say(r, g, "IND Nesmith 19 pts / Walker 7 ast"));  // the fixture's assist leader, J. Walker with 7
  // A low leader, never the whole game's shooting; nobody leaves it empty.
  GameSnapshot low = g;
  low.nba.opp_scorer = "Edwards 3";
  low.nba.opp_extra[0] = '\0';
  CHECK(rows_say(story_rows(low, &st, plays_off), low, "MIN 56% to win / Edwards 3 pts"));
  low.nba.opp_scorer.clear();
  CHECK(rows_say(story_rows(low, &st, plays_off), low, "MIN 56% to win / "));
  // The switches.
  RowLines q = story_rows(g, &st, off);
  CHECK_EQ((int) q.play_at, 0xFF);
  for (int i = 0; i < q.n; i++)
    CHECK(two_rows(q, g, i).find("to win") == std::string::npos);
  // With no story the row is the leaders and the team stats.
  q = story_rows(g, nullptr, off);
  CHECK(q.line[0].form(0) == "Nesmith 19 pts");
  CHECK(q.line[1].form(0) == "Edwards 19 pts");
  CHECK(rows_say(q, g, "IND 55%  MIN 53% / Shooting"));
  CHECK(rows_say(q, g, "IND 9/21  MIN 14/23 / Threes"));
  CHECK(rows_say(q, g, "IND 17  MIN 24 / Rebounds"));
  // A timeout: the team stats first, each number by its name, then the win
  // chance (whether or not it just moved) and both scorers. No play.
  GameSnapshot to = g;
  to.last_play = "Official TV Timeout";
  to.play_team = 0;
  to.play_value = 0;
  st.read(to, 11000);
  RowOptions settled = on;
  settled.win_chance = false;  // no showing is due (WinSwing)
  q = story_rows(to, &st, settled);
  CHECK_EQ((int) q.n, 6);
  CHECK_EQ(two_rows(q, to, 0), std::string("IND 55%  MIN 53% / Shooting"));
  CHECK_EQ(two_rows(q, to, 1), std::string("IND 9/21  MIN 14/23 / Threes"));
  CHECK_EQ(two_rows(q, to, 2), std::string("IND 17  MIN 24 / Rebounds"));
  CHECK_EQ(two_rows(q, to, 3), std::string("MIN 56% to win / Edwards 19 pts"));
  CHECK_EQ(q.line[4].form(0), std::string("Nesmith 19 pts"));
  CHECK_EQ(q.line[5].form(0), std::string("Edwards 19 pts"));
  CHECK_EQ((int) q.play_at, 0xFF);
  CHECK(st.play(to) == nullptr);
  // A run still going at the timeout has a place: a stat gives way to it,
  // and the win chance and both scorers stay.
  {
    Story run;
    GameSnapshot b = g;
    run.read(b, 1000);
    for (int i = 1; i <= 3; i++) {
      b.team_score += 2;
      b.play_id += 1;
      b.play_team = (uint32_t) kPacers;
      b.play_value = 2;
      b.last_play = "Aaron Nesmith makes layup";
      run.read(b, 1000 + 10000 * i);
    }
    b.last_play = "Official TV Timeout";
    b.play_id += 1;
    b.play_team = 0;
    b.play_value = 0;
    run.read(b, 41000);
    q = story_rows(b, &run, settled);
    CHECK_EQ((int) q.n, 6);
    CHECK_EQ(two_rows(q, b, 2).substr(0, 17), std::string("IND on a 6-0 run "));
    CHECK_EQ(two_rows(q, b, 3).substr(0, 14), std::string("MIN 56% to win"));
    CHECK_EQ(q.line[4].form(0), std::string("Nesmith 19 pts"));
    CHECK_EQ(q.line[5].form(0), std::string("Edwards 19 pts"));
  }
  // The win chance switch takes it out of a break too.
  q = story_rows(to, &st, off);
  for (int i = 0; i < q.n; i++)
    CHECK(two_rows(q, to, i).find("to win") == std::string::npos);
  // A playoff game's break: a stat gives way, so the scorers still fit.
  GameSnapshot series = to;
  series.nba.team_wins = 2;
  series.nba.opp_wins = 1;
  q = story_rows(series, &st, settled);
  CHECK_EQ((int) q.n, 6);
  CHECK(rows_say(q, series, "IND 2  MIN 1 / Playoff series"));
  CHECK_EQ(q.line[5].form(0), std::string("Edwards 19 pts"));
  CHECK(row_news(to) != row_news(g));  // the row turns to it
  // The playoff series, the score above has the rest.
  GameSnapshot po = g;
  po.nba.team_wins = 2;
  po.nba.opp_wins = 1;
  CHECK(rows_say(story_rows(po, nullptr, off), po, "IND 2  MIN 1 / Playoff series"));
  // Odd clocks and periods from ESPN are no read.
  {
    Story odd;
    GameSnapshot x = story_read(2147483647, "99999999:00", 10, 8);
    odd.read(x, 1000);
    CHECK_EQ(odd.count(x), 0);
    CHECK_EQ(clock_left("99999999:00"), -1);
    CHECK_EQ(clock_left("20:00"), 1200);
    CHECK_EQ(clock_left("20:01"), -1);
  }
  // A leader's rebounds, and his own when he leads both.
  GameSnapshot lead = g;
  snprintf(lead.nba.team_extra, sizeof(lead.nba.team_extra), "Siakam 9 reb");
  snprintf(lead.nba.opp_extra, sizeof(lead.nba.opp_extra), "Edwards 8 reb");
  q = story_rows(lead, nullptr, off);
  CHECK(rows_say(q, lead, "IND Nesmith 19 pts / Siakam 9 reb"));
  CHECK(rows_say(q, lead, "MIN Edwards 19 pts / and 8 reb"));
  // The first minutes: where it is, then the first play.
  GameSnapshot tip = story_read(1, "20:00", 0, 0);
  tip.venue = "Mitchell Center";
  Story ts;
  ts.read(tip, 1000);
  q = story_rows(tip, &ts, on);
  CHECK_EQ((int) q.n, 1);
  CHECK_EQ(q.line[0].form(0), std::string("vs"));
  CHECK_EQ(q.line[0].form(2), std::string("Mitchell Center"));
  tip.display_clock = "19:40";
  tip.team_score = 3;
  tip.play_id = 11;
  tip.play_team = 6;
  tip.play_value = 3;
  tip.last_play = "Jayden Cooper makes 24-foot three point jumper (Diego Roman assists)";
  ts.read(tip, 11000);
  q = story_rows(tip, &ts, on);
  CHECK_EQ(two_rows(q, tip, 0), std::string("USA three / Cooper from 24 feet"));
  const uint32_t news = ts.play_news();
  // The next play replaces it, a redraw is no news, and a basket ESPN put a
  // play the panel can't read after takes it off.
  GameSnapshot reb = tip;
  reb.play_id = 12;
  reb.play_value = 0;
  reb.play_athlete = "D. Roman";
  reb.last_play = "Diego Roman Defensive Rebound.";
  ts.read(reb, 21000);
  ts.read(reb, 22000);
  CHECK_EQ(two_rows(story_rows(reb, &ts, on), reb, 0), std::string("USA rebound / Roman"));
  CHECK_EQ(ts.play_news(), news + 1);
  reb.play_id = 13;
  reb.play_athlete.clear();
  reb.last_play = "Jump Ball won by South Alabama";
  ts.read(reb, 27000);
  CHECK(ts.play(reb) != nullptr);  // not a play the rows read: the rebound stays
  reb.play_id = 14;
  reb.team_score = 5;
  ts.read(reb, 31000);
  CHECK(ts.play(reb) == nullptr);
  // A play stays for as long as it is the last one (a long review).
  tip.play_id = 15;
  tip.team_score = 8;
  ts.read(tip, 41000);
  CHECK(ts.play(tip) != nullptr);
  ts.read(tip, 87000);
  ts.read(tip, 187000);
  CHECK_EQ(two_rows(story_rows(tip, &ts, on), tip, 0), std::string("USA three / Cooper from 24 feet"));
  // ESPN's play a read before its points: still the last basket.
  Story ahead;
  GameSnapshot soon = tip;
  soon.play_id = 20;
  soon.play_value = 0;
  soon.last_play = "Official TV Timeout";
  soon.play_team = 0;
  ahead.read(soon, 1000);
  soon.play_id = 21;
  soon.play_team = 6;
  soon.play_value = 2;
  soon.last_play = "Jayden Cooper makes layup";
  ahead.read(soon, 11000);
  CHECK(ahead.play(soon) != nullptr);
  soon.play_id = 22;
  soon.play_value = 0;
  soon.last_play = "Jump Ball won by South Alabama";
  soon.team_score += 2;
  ahead.read(soon, 21000);
  CHECK(ahead.play(soon) != nullptr);
  soon.team_score += 2;
  ahead.read(soon, 31000);
  CHECK(ahead.play(soon) == nullptr);
  // Another game's row shows none of it.
  GameSnapshot other = tip;
  other.event_id = "1";
  CHECK(ts.play(other) == nullptr);
  CHECK(!ts.in_step(other, 1));
}

// Every play on the rows, each until the next (story.h hold_play_). The
// words are ESPN's from Iowa at Michigan State and the games recorded
// 11/24; the rows are the ones the owner picked on 1/1/2027.
static void test_play_rows() {
  int64_t id = 500;
  uint32_t ms = 1000;
  Story st;
  RowOptions on;
  auto read = [&](const char *clock, int us, int them, int team, int value, const char *play,
                  const char *athlete = "", const char *type = "") {
    GameSnapshot g = story_read(1, clock, us, them);
    g.play_id = id++;
    g.play_team = (uint32_t) team;
    g.play_value = (int8_t) value;
    g.play_athlete = athlete;
    g.play_type = type;
    g.last_play = play;
    st.read(g, ms);
    ms += 10000;
    return g;
  };
  auto rows = [&](const GameSnapshot &g) {
    RowLines r = story_rows(g, &st, on);
    std::string all;
    for (int i = 0; i < r.n; i++)
      all += (i > 0 ? " | " : "") + two_rows(r, g, i);
    return all;
  };
  // The play's line alone, where a story has the turn after it.
  auto top = [&](const GameSnapshot &g) { return two_rows(story_rows(g, &st, on), g, 0); };
  GameSnapshot g = read("15:00", 10, 11, 0, 0, "Official TV Timeout");
  CHECK(st.play(g) == nullptr);
  // A miss, a rebound and a foul each get the rows.
  g = read("14:50", 10, 11, 6, 2, "Jace Wright misses layup", "J. Wright", "LayUpShot");
  CHECK_EQ(rows(g), std::string("USA miss / Wright layup"));
  g = read("14:46", 10, 11, 50, 0, "Jaxon Blair Defensive Rebound.", "J. Blair", "Defensive Rebound");
  CHECK_EQ(rows(g), std::string("FAMU rebound / Blair"));
  // The basket that takes the lead says so, and the story's own line for it
  // stays off the rows.
  g = read("14:30", 13, 11, 6, 3, "Jayden Cooper makes 24-foot three point jumper", "J. Cooper", "JumpShot");
  CHECK_EQ(rows(g), std::string("USA three / Cooper, USA leads by 2"));
  CHECK(story_says(st, g, "USA takes the lead"));
  RowOptions quiet;
  quiet.last_play = false;
  CHECK(rows_say(story_rows(g, &st, quiet), g, "USA takes the lead / Cooper three"));
  // One that ties it.
  g = read("14:10", 13, 13, 50, 2, "Antonio Baker Jr. makes driving layup", "A. Baker Jr.", "LayUpShot");
  CHECK_EQ(rows(g), std::string("FAMU driving layup / Baker Jr., tied at 13"));
  // The words go when the score has moved on under the same play.
  g.opp_score = 15;
  st.read(g, ms);
  ms += 10000;
  CHECK_EQ(rows(g), std::string("FAMU driving layup / Baker Jr. | FAMU takes the lead / Were down 2"));
  // Two baskets between reads: either could have been the one that took the
  // lead, so the play says only what it was.
  g = read("13:40", 18, 15, 6, 3, "Jayden Cooper makes 24-foot three point jumper", "J. Cooper", "JumpShot");
  CHECK_EQ(top(g), std::string("USA three / Cooper from 24 feet"));
  // A lead that only grows says nothing more.
  g = read("13:20", 20, 15, 6, 2, "Jayden Cooper makes layup", "J. Cooper", "LayUpShot");
  CHECK_EQ(rows(g).substr(0, 18), std::string("USA layup / Cooper"));
  // Free throws: one line for the trip, made of those shot so far. A
  // substitution and the rebound of a missed first one don't end it.
  g = read("13:05", 20, 15, 6, 0, "Foul on Jayden Cooper.", "J. Cooper", "PersonalFoul");
  CHECK_EQ(rows(g), std::string("USA foul / Cooper"));
  g = read("13:05", 20, 15, 50, 1, "Jaxon Blair misses free throw 1 of 3", "J. Blair", "MadeFreeThrow");
  CHECK_EQ(rows(g), std::string("FAMU at the line / Blair 0 of 1"));
  const uint32_t shape = row_shape(story_rows(g, &st, on).line[0].forms);
  g = read("13:05", 20, 15, 50, 0, "Florida A&M Deadball Team Rebound.", "", "Dead Ball Rebound");
  CHECK_EQ(rows(g), std::string("FAMU at the line / Blair 0 of 1"));
  g = read("13:05", 20, 16, 50, 1, "Jaxon Blair makes free throw 2 of 3", "J. Blair", "MadeFreeThrow");
  CHECK_EQ(top(g), std::string("FAMU at the line / Blair 1 of 2"));
  g = read("13:05", 20, 16, 6, 0, "Daisean Williford subbing in for South Alabama", "D. Williford", "Substitution");
  g = read("13:05", 20, 17, 50, 1, "Jaxon Blair makes free throw 3 of 3", "J. Blair", "MadeFreeThrow");
  CHECK_EQ(rows(g), std::string("FAMU at the line / Blair 2 of 3"));
  // The same line to the page, so it changes in place.
  CHECK_EQ(row_shape(story_rows(g, &st, on).line[0].forms), shape);
  // A trip the panel came to late: which one it was, not a count.
  g = read("12:40", 20, 17, 50, 0, "Foul on Jaxon Blair.", "J. Blair", "PersonalFoul");
  g = read("12:40", 21, 17, 6, 1, "Jayden Cooper makes free throw 2 of 2", "J. Cooper", "MadeFreeThrow");
  CHECK_EQ(rows(g), std::string("USA at the line / Cooper makes the 2nd"));
  // Nor a count across two trips: his 1st of one, then the 2nd of another.
  g = read("12:20", 21, 17, 50, 1, "Jaxon Blair misses free throw 1 of 2", "J. Blair", "MadeFreeThrow");
  g = read("12:10", 21, 17, 6, 0, "Diego Roman Defensive Rebound.", "D. Roman", "Defensive Rebound");
  g = read("11:50", 21, 18, 50, 1, "Jaxon Blair makes free throw 2 of 2", "J. Blair", "MadeFreeThrow");
  CHECK_EQ(rows(g), std::string("FAMU at the line / Blair makes the 2nd"));
  // A free throw that ties it or takes the lead, when there is room.
  g = read("11:30", 21, 20, 50, 2, "Jaxon Blair makes layup", "J. Blair", "LayUpShot");
  g = read("11:20", 21, 21, 50, 1, "Jaxon Blair makes free throw 1 of 1", "J. Blair", "MadeFreeThrow");
  CHECK_EQ(rows(g), std::string("FAMU at the line / Blair 1 of 1, tied at 21"));
  // A timeout takes the play off; play starts over with the next one.
  g = read("11:20", 21, 21, 0, 0, "Official TV Timeout");
  CHECK(st.play(g) == nullptr);
  g = read("11:20", 21, 21, 6, 0, "Daisean Williford subbing in for South Alabama", "D. Williford", "Substitution");
  CHECK(st.play(g) == nullptr);
  g = read("11:05", 21, 21, 6, 0, "Diego Roman Steal.", "D. Roman", "Steal");
  CHECK_EQ(rows(g), std::string("USA steal / Roman"));
  // A name too long for the words beside it keeps the play.
  g = read("10:50", 23, 21, 6, 2, "Bartholomew Montgomery-Washington makes layup", "B. Montgomery-Washington", "LayUpShot");
  CHECK_EQ(rows(g), std::string("USA layup / USA leads by 2"));

  // Halftime does too, when no read landed on the end of the half: ESPN's
  // last play is still the half's last one when the next half opens.
  g = read("0:40", 23, 21, 6, 0, "Diego Roman Steal.", "D. Roman", "Steal");
  CHECK_EQ(rows(g), std::string("USA steal / Roman"));
  g = story_read(1, "0:00", 23, 21);
  g.play_id = id - 1;
  g.play_team = 6;
  g.play_athlete = "D. Roman";
  g.play_type = "Steal";
  g.last_play = "Diego Roman Steal.";
  g.nba.phase = Phase::HALFTIME;
  st.read(g, ms);
  ms += 10000;
  CHECK(st.play(g) == nullptr);
  g.nba.phase = Phase::PLAY;
  g.period = 2;
  g.display_clock = "20:00";
  st.read(g, ms);
  ms += 10000;
  CHECK(st.play(g) == nullptr);

  // A story takes one turn after the play that made it, then the play has
  // the rows again; a break shows it whether or not it is news.
  st = Story();
  ms = 1000;
  g = read("20:00", 0, 0, 0, 0, "Jump Ball won by South Alabama", "", "Jumpball");
  g = read("19:45", 2, 0, 6, 2, "Jayden Cooper makes layup", "J. Cooper", "LayUpShot");
  CHECK_EQ(rows(g), std::string("USA layup / Cooper"));  // the game's first points: no "leads by"
  g = read("19:30", 4, 0, 6, 2, "Jayden Cooper makes layup", "J. Cooper", "LayUpShot");
  g = read("19:15", 6, 0, 6, 2, "Diego Roman makes 2-foot dunk", "D. Roman", "DunkShot");
  CHECK_EQ(rows(g), std::string("USA dunk / Roman | USA on a 6-0 run / Cooper 4 of the 6"));
  CHECK_EQ((int) story_rows(g, &st, on).story_at, 1);
  g = read("19:00", 6, 0, 50, 2, "Jaxon Blair misses layup", "J. Blair", "LayUpShot");
  CHECK_EQ(rows(g), std::string("FAMU miss / Blair layup"));
  CHECK(story_says(st, g, "USA on a 6-0 run"));
  g = read("18:55", 6, 0, 0, 0, "Official TV Timeout");
  CHECK(rows_say(story_rows(g, &st, on), g, "USA on a 6-0 run / Cooper 4 of the 6"));
}

// The details from the box score: only what the reads prove.
static void test_story_box() {
  struct Box {
    int fm, fa, tm, ta, lm, la;
  };
  int64_t id = 100;
  auto at = [&](const char *clock, int us, int them, Box a, Box b, int team, int value, const char *play) {
    GameSnapshot g = story_read(1, clock, us, them);
    auto set = [](Basketball::Box &x, const Box &v) {
      x.has = x.has_ft = v.fa > 0;
      x.fg_made = (uint8_t) v.fm, x.fg_tried = (uint8_t) v.fa, x.three_made = (uint8_t) v.tm;
      x.three_tried = (uint8_t) v.ta, x.ft_made = (uint8_t) v.lm, x.ft_tried = (uint8_t) v.la;
    };
    set(g.nba.team_box, a);
    set(g.nba.opp_box, b);
    g.play_id = id++;
    g.play_team = (uint32_t) team;
    g.play_value = (int8_t) value;
    g.last_play = play;
    g.nba.team_scorer = "Langsy 8";
    return g;
  };
  auto detail_of = [](const Story &st, const GameSnapshot &g, StoryKind kind, int side) {
    for (int i = 0; i < st.count(g); i++)
      if (st.line(i).kind == kind && st.line(i).side == side)
        return std::string(st.line(i).detail);
    return std::string("no line");
  };
  // 2-2, then USA makes four of six for nine while FAMU misses five, four of
  // them threes.
  auto play = [&](Story &st, int lag) {
    const Box u0{1, 1, 0, 0, 0, 0}, f0{1, 1, 0, 0, 0, 0};
    GameSnapshot g = at("20:00", 0, 0, {}, {}, 0, 0, "");
    st.read(g, 1000);
    g = at("19:40", 2, 0, u0, {}, 6, 2, "A Cooper makes layup");
    st.read(g, 11000);
    g = at("19:10", 2, 2, u0, f0, 50, 2, "B Parker makes layup");
    st.read(g, 21000);
    g = at("18:30", 5, 2, {2, 3, 1, 1, 0, 0}, {1, 2, 0, 1, 0, 0}, 6, 3, "A Cooper makes 24-foot three point jumper");
    st.read(g, 31000);
    g = at("17:50", 7, 2, {3, 5, 1, 2, 0, 0}, {1, 4, 0, 3, 0, 0}, 6, 2, "A Cooper makes layup");
    st.read(g, 41000);
    // The box score of the last basket comes a read late in one of the runs.
    const Box late{4, 6, 1, 2, 0, 0}, done{5, 7, 1, 2, 0, 0};
    g = at("16:50", 11, 2, done, {1, 6, 0, 4, 0, 0}, 6, 2, "A Cooper makes layup");
    if (lag) {
      g.nba.team_box.fg_made = (uint8_t) late.fm;
      g.nba.team_box.fg_tried = (uint8_t) late.fa;
    }
    st.read(g, 51000);
    return g;
  };
  {
    Story st;
    GameSnapshot g = play(st, 0);
    CHECK(st.in_step(g, 1));
    CHECK_EQ(detail_of(st, g, StoryKind::RUN, 1), std::string("4 of 6 shooting"));
    CHECK_EQ(detail_of(st, g, StoryKind::DROUGHT, 2), std::string("0 of 5, 0 of 4 on 3s"));
    RowOptions o;
    CHECK(rows_say(story_rows(g, &st, o), g, "USA on a 9-0 run / 4 of 6 shooting"));
    // One story a read after the play: the drought waits for its own news,
    // or for the rows without a play.
    CHECK(!rows_say(story_rows(g, &st, o), g, "FAMU scoreless 2:20 / 0 of 5, 0 of 4 on 3s"));
    o.last_play = false;
    CHECK(rows_say(story_rows(g, &st, o), g, "FAMU scoreless 2:20 / 0 of 5, 0 of 4 on 3s"));
  }
  {
    // The box score is behind the score: no shooting, the leader instead.
    Story st;
    GameSnapshot g = play(st, 1);
    CHECK(!st.in_step(g, 1));
    // Two baskets came in one read, so who scored the 9 isn't known either:
    // what it did to the score, which is.
    CHECK_EQ(detail_of(st, g, StoryKind::RUN, 1), std::string("Was tied, now up 9"));
    RowOptions o;
    CHECK(rows_say(story_rows(g, &st, o), g, "USA on a 9-0 run / Was tied, now up 9"));
    // A drought is never over a leader.
    CHECK_EQ(detail_of(st, g, StoryKind::DROUGHT, 2), std::string("Outscored 9-0"));
    for (int i = 0; i < story_rows(g, &st, o).n; i++)
      CHECK(story_rows(g, &st, o).line[i].form(0).find("scoreless") == std::string::npos ||
            story_rows(g, &st, o).line[i].form(1).find(" pts") == std::string::npos);
  }
  {
    // A miss ESPN's last play tells of that the box doesn't have yet.
    Story st;
    play(st, 0);
    GameSnapshot g = at("16:30", 11, 2, {5, 7, 1, 2, 0, 0}, {1, 6, 0, 4, 0, 0}, 50, 0,
                        "B Parker misses 22-foot three point jumper");
    st.read(g, 61000);
    CHECK(!st.in_step(g, 2));
    CHECK_EQ(detail_of(st, g, StoryKind::DROUGHT, 2), std::string("Outscored 9-0"));
    g.nba.opp_box.fg_tried = 7;
    g.nba.opp_box.three_tried = 5;
    st.read(g, 71000);
    CHECK(st.in_step(g, 2));
    CHECK_EQ(detail_of(st, g, StoryKind::DROUGHT, 2), std::string("0 of 6, 0 of 5 on 3s"));
  }
  {
    // Joined in the middle of a run: the shots before the first read aren't
    // known, so the run's own start is.
    Story st;
    GameSnapshot g = at("9:00", 20, 10, {8, 20, 2, 5, 2, 2}, {4, 15, 1, 5, 1, 2}, 6, 0, "A Cooper Offensive Rebound.");
    st.read(g, 1000);
    g = at("8:30", 23, 10, {9, 22, 3, 6, 2, 2}, {4, 16, 1, 5, 1, 2}, 6, 3, "A Cooper makes 24-foot three point jumper");
    st.read(g, 11000);
    g = at("8:00", 26, 10, {10, 23, 4, 7, 2, 2}, {4, 17, 1, 5, 1, 2}, 6, 3, "A Cooper makes 24-foot three point jumper");
    st.read(g, 21000);
    const std::string d = detail_of(st, g, StoryKind::RUN, 1);
    CHECK_EQ(d, std::string("All 6 by Cooper"));
  }
  {
    // Who scored a run: named when every basket in it was one and named. The
    // last came with no name, and takes it a read later.
    Story st;
    GameSnapshot g = at("20:00", 0, 0, {}, {}, 0, 0, "");
    st.read(g, 1000);
    g = at("19:40", 2, 0, {}, {}, 6, 2, "A Cooper makes layup");
    st.read(g, 11000);
    g = at("19:10", 4, 0, {}, {}, 6, 2, "A Cooper makes jumper");
    st.read(g, 21000);
    g = at("18:40", 6, 0, {}, {}, 6, 2, "team makes layup");
    st.read(g, 31000);
    CHECK_EQ(detail_of(st, g, StoryKind::RUN, 1), std::string("Was tied, now up 6"));
    g.last_play = "B Parker makes layup";
    st.read(g, 33000);
    CHECK_EQ(detail_of(st, g, StoryKind::RUN, 1), std::string("Cooper 4 of the 6"));
    // Another player's share of a longer run isn't enough: three scorers.
    g = at("18:20", 8, 0, {}, {}, 6, 2, "C Adams makes layup");
    st.read(g, 41000);
    CHECK_EQ(detail_of(st, g, StoryKind::RUN, 1), std::string("Cooper 4 of the 8"));
    g = at("18:00", 10, 0, {}, {}, 6, 2, "D Evans makes layup");
    st.read(g, 51000);
    CHECK_EQ(detail_of(st, g, StoryKind::RUN, 1), std::string("4 different scorers"));
    // A play that went with another basket isn't counted for a second.
    g = at("17:40", 12, 0, {}, {}, 6, 2, "D Evans makes layup");
    g.play_id = g.play_id - 1;  // the same play as before
    st.read(g, 61000);
    CHECK_EQ(detail_of(st, g, StoryKind::RUN, 1), std::string("Was tied, now up 12"));
  }
  {
    // A newer basket with no name yet takes the old play off the row.
    Story st;
    GameSnapshot g = at("20:00", 0, 0, {}, {}, 0, 0, "");
    st.read(g, 1000);
    g = at("19:40", 0, 0, {}, {}, 50, 0, "Arquevius Parker Steal.");
    st.read(g, 11000);
    CHECK(st.play(g) != nullptr);
    g = at("19:30", 0, 0, {}, {}, 6, 2, "team makes 3-foot shot");
    st.read(g, 21000);
    CHECK(st.play(g) == nullptr);
  }
  {
    // ESPN sends a basket's name a read late: the line that waited for it
    // takes it then.
    Story st;
    GameSnapshot g = at("20:00", 0, 0, {}, {}, 0, 0, "");
    st.read(g, 1000);
    for (int i = 1; i <= 4; i++) {
      g = at(i == 1 ? "19:40" : i == 2 ? "19:10" : i == 3 ? "18:40" : "18:20", 2 * i, 0, {}, {}, 6, 2, "A Cooper makes layup");
      st.read(g, 1000 + 10000 * (uint32_t) i);
    }
    g = at("18:00", 8, 2, {}, {}, 50, 2, "team makes layup");
    st.read(g, 51000);
    CHECK(rows_say(story_rows(g, &st, RowOptions()), g, "FAMU ends an 8-0 run / First in over 1 minute"));
    g.last_play = "Daisean Williford makes layup";
    st.read(g, 53000);
    CHECK(rows_say(story_rows(g, &st, RowOptions()), g, "FAMU Williford ends run / Layup"));
  }
  {
    // Two players with one last name are two players.
    Story st;
    GameSnapshot g = at("20:00", 0, 0, {}, {}, 0, 0, "");
    st.read(g, 1000);
    g = at("19:40", 2, 0, {}, {}, 6, 2, "Stephen Williams makes layup");
    st.read(g, 11000);
    g = at("19:10", 4, 0, {}, {}, 6, 2, "Roderick Williams makes jumper");
    st.read(g, 21000);
    g = at("18:40", 6, 0, {}, {}, 6, 2, "Stephen Williams makes layup");
    st.read(g, 31000);
    CHECK_EQ(detail_of(st, g, StoryKind::RUN, 1), std::string("Williams 4 of the 6"));
  }
  {
    // A drought with the other side scoreless too: the last basket, else that.
    Story st;
    GameSnapshot g = at("20:00", 0, 0, {}, {}, 0, 0, "");
    st.read(g, 1000);
    g = at("19:40", 0, 2, {}, {}, 50, 2, "B Parker makes layup");
    st.read(g, 11000);
    g = at("19:20", 2, 2, {}, {}, 6, 2, "A Cooper makes layup");
    st.read(g, 21000);
    g = at("18:20", 2, 2, {}, {}, 6, 0, "A Cooper misses jumper");
    st.read(g, 31000);
    g = at("17:20", 2, 2, {}, {}, 6, 0, "A Cooper misses jumper");
    st.read(g, 41000);
    g = at("17:10", 2, 2, {}, {}, 6, 0, "A Cooper misses jumper");
    st.read(g, 51000);
    CHECK_EQ(detail_of(st, g, StoryKind::DROUGHT, 2), std::string("Outscored 2-0"));
    CHECK_EQ(detail_of(st, g, StoryKind::DROUGHT, 1), std::string("Last: Cooper layup"));
  }
  {
    // The second half's score, over the shooting since it began.
    Story st;
    GameSnapshot g = at("20:00", 0, 0, {}, {}, 0, 0, "");
    st.read(g, 1000);
    g = at("0:50", 10, 13, {4, 11, 1, 3, 1, 1}, {5, 13, 1, 4, 2, 2}, 6, 0, "A Cooper Offensive Rebound.");
    st.read(g, 11000);
    g = at("0:00", 12, 14, {5, 12, 1, 3, 1, 1}, {6, 14, 1, 4, 1, 2}, 6, 0, "End of the 1st half");
    st.read(g, 21000);
    g = at("20:00", 12, 14, {5, 12, 1, 3, 1, 1}, {6, 14, 1, 4, 1, 2}, 6, 0, "A Cooper Offensive Rebound.");
    g.period = 2;
    st.read(g, 1200000);
    g = at("18:40", 16, 15, {7, 14, 1, 3, 1, 1}, {6, 14, 1, 4, 2, 3}, 6, 0, "A Cooper Offensive Rebound.");
    g.period = 2;
    st.read(g, 1210000);
    g = at("17:20", 20, 17, {9, 17, 1, 3, 1, 1}, {7, 15, 1, 4, 2, 3}, 6, 0, "A Cooper Offensive Rebound.");
    g.period = 2;
    st.read(g, 1220000);
    g = at("17:10", 23, 17, {10, 18, 2, 4, 1, 1}, {7, 16, 1, 4, 2, 3}, 6, 0, "A Cooper Offensive Rebound.");
    g.period = 2;
    st.read(g, 1230000);
    CHECK_EQ(detail_of(st, g, StoryKind::PERIOD, 1), std::string("5 of 6 shooting"));
    // The box behind the score: what halftime was.
    g = at("16:40", 25, 17, {10, 18, 2, 4, 1, 1}, {7, 16, 1, 4, 2, 3}, 6, 0, "A Cooper Offensive Rebound.");
    g.period = 2;
    st.read(g, 1230000);
    CHECK_EQ(detail_of(st, g, StoryKind::PERIOD, 1), std::string("Down 2 at halftime"));
    // Never in the first period, whose score is the game's.
    Story first;
    g = at("20:00", 0, 0, {}, {}, 0, 0, "");
    first.read(g, 1000);
    g = at("15:00", 14, 2, {}, {}, 0, 0, "");
    first.read(g, 2000);
    CHECK_EQ(detail_of(first, g, StoryKind::PERIOD, 1), std::string("no line"));
  }
  {
    // A hot hand: 8 of the side's last 10, each named.
    Story st;
    GameSnapshot g = at("20:00", 0, 0, {}, {}, 0, 0, "");
    st.read(g, 1000);
    const char *who[] = {"A Cooper makes jumper", "A Cooper makes layup", "B Parker makes layup", "A Cooper makes layup",
                         "A Cooper makes layup"};
    const char *clock[] = {"19:20", "18:50", "18:20", "17:50", "17:20"};
    for (int i = 0; i < 5; i++) {
      g = at(clock[i], 2 + 2 * i, i, {}, {}, 6, 2, who[i]);
      st.read(g, 11000 + 10000 * (uint32_t) i);
      g = at(clock[i], 2 + 2 * i, 1 + i, {}, {}, 50, 1, "X Young makes free throw 1 of 1");
      st.read(g, 15000 + 10000 * (uint32_t) i);
    }
    CHECK(st.count(g) > 0);
    CHECK(rows_say(story_rows(g, &st, RowOptions()), g, "USA Cooper has 8 / of their last 10 points"));
  }
}

static void test_story_sides() {
  // The same game read from the other team's side (two favorites playing each
  // other, or a game Live games had away team first): each has its own story,
  // and a side's line is never the other team's.
  StoryBook book;
  GameSnapshot g = story_read(1, "20:00", 0, 0);
  g.team_id = 6, g.opp_id = 50;
  g.team_abbr = "USA", g.opp_abbr = "FAMU";
  auto flip = [](const GameSnapshot &x) {
    GameSnapshot f = x;
    std::swap(f.team_abbr, f.opp_abbr);
    std::swap(f.team_score, f.opp_score);
    std::swap(f.team_id, f.opp_id);
    std::swap(f.nba.team_box, f.nba.opp_box);
    std::swap(f.nba.team_scorer, f.nba.opp_scorer);
    return f;
  };
  auto at = [&](const char *clock, int us, int them) {
    g.display_clock = clock;
    g.team_score = us;
    g.opp_score = them;
    return g;
  };
  book.read(at("20:00", 0, 0), 1000);
  book.read(at("19:20", 2, 0), 11000);
  book.read(at("18:50", 4, 0), 21000);
  book.read(at("18:20", 6, 0), 31000);
  GameSnapshot now = at("18:00", 8, 0);
  book.read(now, 41000);
  CHECK(book.find(now) != nullptr);
  CHECK(story_says(*book.find(now), now, "USA on an 8-0 run"));
  // Flipped: FAMU is ours now. Nothing of USA's is drawn as FAMU's.
  GameSnapshot other = flip(now);
  CHECK(book.find(other) == nullptr);
  book.read(other, 42000);
  CHECK(book.find(other) != nullptr);
  for (int i = 0; i < book.find(other)->count(other); i++)
    CHECK(book.find(other)->line(i).kind != StoryKind::RUN);
  CHECK(!story_says(*book.find(other), other, "FAMU on an 8-0 run"));
  // And back: USA's own story is where it was.
  CHECK(story_says(*book.find(now), now, "USA on an 8-0 run"));
  // A read of the same game for a side, over and over, from a redraw.
  const uint32_t news = book.find(now)->news();
  for (int i = 0; i < 20; i++)
    book.read(now, 42000 + 100 * (uint32_t) i);
  CHECK_EQ(book.find(now)->news(), news);
}

static void test_row_forms() {
  RowLines r;
  RowLine *l = r.put("on an 8-0 run", "3 of 4 shooting", nullptr, 6);
  CHECK(l != nullptr);
  char a[40], b[8];
  l->form_to(0, a);
  CHECK_EQ(std::string(a), std::string("on an 8-0 run"));
  l->form_to(1, a);
  CHECK_EQ(std::string(a), std::string("3 of 4 shooting"));
  l->form_to(2, a);
  CHECK_EQ(std::string(a), std::string(""));
  l->form_to(0, b);  // cut to fit
  CHECK_EQ(std::string(b), std::string("on an 8"));
  CHECK_EQ(l->form(0), std::string("on an 8-0 run"));
  CHECK(r.put("", "x", nullptr, 5) == nullptr);
  CHECK_EQ((int) r.put("x", "", "what", 5)->secs, 5);
  CHECK_EQ(row_glyphs("Doncic"), (size_t) 6);
  CHECK_EQ(row_glyphs("Dončić"), (size_t) 6);
}

static void test_play_blocks() {
  // The NBA's block is the shooter's play in ESPN's data, the blocker's here.
  GameSnapshot g = story_read(2, "10:00", 40, 38);
  g.nba.regulation = 4;
  g.team_id = 6;
  g.opp_id = 50;
  g.play_team = 50;
  g.play_value = 0;
  g.last_play = "Peyton Watson blocks Josh Giddey's driving dunk";
  g.play_type = "Driving Dunk Shot";
  PlayPair p;
  CHECK(play_pair(g, p));
  CHECK_EQ((int) p.side, 1);
  CHECK_EQ(std::string(p.what), std::string("block"));
  CHECK_EQ(std::string(p.detail), std::string("Watson on Giddey"));
  CHECK(!p.basket);
  bool shot = false;
  CHECK_EQ(play_shooter(g, shot), 2);
  CHECK(shot);
  // No "blocks" in college's: "Koby Brea Block." with his own team.
  g.play_team = 6;
  g.last_play = "Koby Brea Block.";
  CHECK(play_pair(g, p));
  CHECK_EQ((int) p.side, 1);
}

static void test_row_shape() {
  CHECK(row_shape("Langsy 21 pts") == row_shape("Langsy 23 pts"));
  CHECK(row_shape("Langsy 21 pts") != row_shape("Roman 21 pts"));
  CHECK(row_shape("on a 9-0 run\n4 of 6 shooting") == row_shape("on a 9-0 run\nOutscored 9-0"));
  CHECK(row_shape("") != 0);
  // A substitution in a timeout keeps the stats; a play ends them.
  GameSnapshot g = story_read(2, "10:00", 40, 38);
  g.last_play = "Daisean Williford subbing in for Florida A&M";
  CHECK(!basketball_break(g));
  CHECK(basketball_break(g, true));
  CHECK_EQ(row_news(g), std::string(""));
  CHECK_EQ(row_news(g, true), std::string("break"));
}

static void test_line_score() {
  // NHL final, WSH 5-3 over PIT, read as Washington's panel
  GameSnapshot f = nhl_event("fixtures/event_nhl_final.json", kCapitals);
  CHECK_EQ((int) f.team_line_count, 3);
  CHECK_EQ((int) f.team_lines[0], 2);
  CHECK_EQ((int) f.opp_lines[2], 0);
  {
    // A period value past int's range (found by the fuzzer) is capped, not cast
    std::string json = slurp("fixtures/event_nhl_final.json");
    const std::string first = "\"linescores\":[{\"value\":2.0}";
    size_t at = json.find(first);
    CHECK(at != std::string::npos);
    json.replace(at, first.size(), "\"linescores\":[{\"value\":1.40187e+10}");
    GameSnapshot big;
    CHECK(parse_event_str(json, Sport::HOCKEY, kCapitals, big, root_id(json)));
    CHECK(big.team_lines[0] == 255 || big.opp_lines[0] == 255);
  }
  CHECK(line_score_due(f));
  LineScoreText t = line_score_text(f, 128);
  CHECK_EQ((int) t.font, 12);
  CHECK(!t.columns);
  CHECK_EQ((int) t.abbr_cols, 4);
  CHECK_EQ(t.head, std::string(" 1  2  3  T"));
  CHECK_EQ(t.body, std::string(" 2  2  1  5\n 1  2  0  3"));
  CHECK_EQ(t.title, std::string("Final"));
  t = line_score_text(f, 64);
  CHECK_EQ((int) t.font, 8);
  CHECK(t.columns);
  CHECK_EQ(t.body, std::string("1     2    1\n2     2    2\n3     1    0\nT     5    3"));

  // A regular-season shootout: periods 4 and 5 fold into one SO column
  GameSnapshot so = nhl_event("fixtures/event_nhl_final_so.json", kPenguins);
  t = line_score_text(so, 128);
  CHECK_EQ(t.head, std::string(" 1  2  3 SO  T"));
  CHECK_EQ(t.body, std::string(" 1  1  2  0  4\n 1  0  3  1  5"));
  CHECK_EQ(t.title, std::string("Final/SO"));
  t = line_score_text(so, 64);
  CHECK_EQ(t.body, std::string("1     1    1\n2     1    0\n3     2    3\nSO    0    1\nT     4    5"));

  // Live hockey is not halftime: no line score
  GameSnapshot live = nhl_event("fixtures/event_nhl_live.json", kAvalanche);
  CHECK(!line_score_due(live));
  CHECK_EQ((int) line_score_text(live, 128).font, 0);

  // WNBA halftime: the quarters still to play are blank
  GameSnapshot h = hoops_event("fixtures/event_wnba_half.json", kLiberty);
  CHECK(at_halftime(h));
  CHECK(line_score_due(h));
  t = line_score_text(h, 128);
  CHECK_EQ((int) t.font, 12);
  CHECK_EQ(t.head, std::string(" 1  2  3  4   T"));
  CHECK_EQ(t.body, std::string("26 28        54\n26 30        56"));
  CHECK_EQ(t.title, std::string("Halftime"));
  t = line_score_text(h, 64);
  CHECK_EQ(t.body, std::string("1H   54   56\n2H          \nT    54   56"));

  // MLB final, CLE 9-3 at CHW: innings in threes, then R H E
  GameSnapshot m = mlb_event("fixtures/event_mlb_final.json", kWhiteSox);
  t = line_score_text(m, 128);
  CHECK_EQ((int) t.font, 8);
  CHECK_EQ(t.head, std::string("123 456 789  R  H E"));
  CHECK_EQ(t.body.substr(0, t.body.find('\n')), std::string("100 101 000  3  " + std::to_string(m.mlb.team_hits) +
                                                             " " + std::to_string(m.mlb.team_errors)));
  t = line_score_text(m, 64);
  CHECK_EQ(t.body.substr(0, 12), std::string("R     3    9"));

  // The home side ahead after the top of the 9th never bats in it: an x
  GameSnapshot x = m;
  x.team_line_count = 8;
  t = line_score_text(x, 128);
  CHECK_EQ(t.body.substr(0, 12), std::string("100 101 00x "));
  // Extra innings that no longer fit in threes, then a 10-run inning
  GameSnapshot ex = m;
  ex.team_line_count = ex.opp_line_count = 12;
  t = line_score_text(ex, 128);
  CHECK_EQ(t.head.substr(0, 13), std::string("123456789012 "));
  ex.opp_lines[2] = 11;
  t = line_score_text(ex, 128);
  CHECK(t.head.find("R") != std::string::npos);
  CHECK((int) (t.abbr_cols + t.head.size()) * 5 <= 128);

  // Football final with overtime folded into one column, at 128 in the small font
  GameSnapshot sea;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_super_bowl.json"), Sport::FOOTBALL, 26, sea, "401772988"));
  t = line_score_text(sea, 128);
  CHECK_EQ(t.head, std::string(" 1  2  3  4   T"));
  CHECK_EQ(t.body, std::string(" 3  6  3 17  29\n 0  0  0 13  13"));
  GameSnapshot ot = sea;
  ot.team_line_count = ot.opp_line_count = 6;
  ot.team_lines[4] = 0;
  ot.team_lines[5] = 6;
  ot.opp_lines[4] = 3;
  ot.opp_lines[5] = 0;
  t = line_score_text(ot, 128);
  CHECK_EQ(t.head, std::string(" 1  2  3  4 OT   T"));
  CHECK_EQ((int) t.font, 8);  // an OT column takes the small font
  t = line_score_text(ot, 64);
  CHECK_EQ(t.body, std::string("1H    9    0\n2H   20   13\nOT    6    3\nT    29   13"));

  // A soccer final has no line score
  GameSnapshot epl;
  CHECK(parse_event_str(slurp("fixtures/event_epl_final.json"), Sport::SOCCER, 359, epl, ""));
  CHECK(!line_score_due(epl));
  CHECK_EQ(epl.headline, std::string("Guimar\xc3\xa3" "es stunner helps Arsenal keep perfect start"));
  CHECK_EQ(so.headline, std::string("Blake's shootout goal rescues Hurricanes in 5-4 win over Penguins"));
  CHECK_EQ(f.headline, std::string(""));
}

// A live football snapshot for the scoring log, DAL (away, ours) at PHI.
static GameSnapshot log_read(int us, int them, int period, const char *clock, const char *type = "",
                             int value = 0, uint32_t team = 0, const char *who = "", int yards = 0,
                             const char *text = "") {
  GameSnapshot g;
  g.valid = true;
  g.state = GameState::IN;
  g.event_id = "401";
  g.team_abbr = "DAL";
  g.opp_abbr = "PHI";
  g.team_id = 6;
  g.opp_id = 21;
  g.team_score = us;
  g.opp_score = them;
  g.period = period;
  g.display_clock = clock;
  g.play_type = type;
  g.play_value = (int8_t) value;
  g.play_team = team;
  g.play_athlete = who;
  g.play_yards = (int16_t) yards;
  g.last_play = text;
  return g;
}

// The UFL on the football board (fixtures/README.md): its tries of 1, 2 and 3
// points, its 4-point field goal and its overtime with no clock. ESPN's
// documents of its 2026 season are all finals, with no play, drive or leader
// in them, so the reads of a game under way here are made by hand.
#if LEAGUE_UFL()
constexpr uint32_t kStallions = 126073, kRenegades = 112647;

// The recorded overtime final put back in play with a clock like the NFL's.
static GameSnapshot ufl_overtime(const char *detail, int away, int home, int espn_league = 37,
                                 const char *clock = "0:00") {
  JsonDocument doc;
  CHECK(!deserializeJson(doc, slurp("fixtures/event_ufl_ot.json")));
  CHECK_EQ(std::string(doc["uid"] | ""), std::string("s:20~l:37~e:401857550"));
  doc["uid"] = "s:20~l:" + std::to_string(espn_league) + "~e:401857550";
  JsonObject status = doc["status"];
  status["displayClock"] = clock;
  status["type"]["name"] = "STATUS_IN_PROGRESS";
  status["type"]["state"] = "in";
  status["type"]["completed"] = false;
  status["type"]["shortDetail"] = detail;
  JsonArray sides = doc["competitions"][0]["competitors"];
  for (JsonObject c : sides) {
    c["score"] = std::to_string(c["homeAway"] == "home" ? home : away);
    c.remove("winner");
  }
  std::string json;
  serializeJson(doc, json);
  GameSnapshot g;
  CHECK(parse_event_str(json, Sport::FOOTBALL, kStallions, g, "401857550"));
  return g;
}

// A read of a UFL game, as log_read.
static GameSnapshot ufl_read(int us, int them, int period, const char *clock) {
  GameSnapshot g = log_read(us, them, period, clock);
  g.ufl = true;
  return g;
}

static void test_ufl() {
  const LeagueInfo *l = league_by_key("ufl");
  CHECK(l != nullptr && l->league == League::UFL && l->sport == Sport::FOOTBALL && l->season_list && !l->logo_by_id);
  CHECK_EQ((int) League::UFL, 29);  // saved on panels: never renumbered
  CHECK_EQ(league_live_name(League::UFL), std::string("UFL"));
  const std::string base = "https://site.api.espn.com/apis/site/v2/sports/football/ufl";
  CHECK_EQ(team_url(League::UFL, kStallions), base + "/teams/126073");
  CHECK_EQ(scoreboard_url(League::UFL, 0, parse_iso8601_z("2026-05-10T00:00Z"), false),
           base + "/scoreboard?dates=20260509");
  int clubs = 0;
  for (const Team &t : kTeams)
    if (t.league == League::UFL) {
      clubs++;
      CHECK(strlen(t.abbr) <= 4);
      if (t.espn_id == 112646)
        CHECK_EQ(team_option(t), std::string("UFL: DC Defenders"));
    }
  CHECK_EQ(clubs, 8);

  // BHAM 21, DAL 17 on 5/9/2026, tied at 17 after regulation.
  TickerOptions o, quiet;
  quiet.clock = false;
  GameSnapshot f;
  CHECK(parse_event_str(slurp("fixtures/event_ufl_ot.json"), Sport::FOOTBALL, kStallions, f, "401857550"));
  CHECK(f.state == GameState::POST && f.completed && f.team_winner && f.team_home);
  CHECK_EQ(f.team_logo, team_logo_url(League::UFL, kStallions, "BHAM"));
  CHECK_EQ(f.opp_logo, team_logo_url(League::UFL, kRenegades, "DAL"));
  CHECK_EQ(clock_text(f), std::string("Final/OT"));
  CHECK_EQ(status_text(f, o, ""), std::string("Final | BHAM 3-4 | DAL 3-4"));
  CHECK(f.team_line_count == 5 && f.team_lines[4] == 4);
  CHECK(!football_shootout(f));
  // No timeouts in the document: no marks that say none are left.
  CHECK(!timeouts_known(f));
  f.opp_timeouts = 1;
  CHECK(timeouts_known(f));
  // Its last game, on a neutral field.
  GameSnapshot b;
  CHECK(parse_event_str(slurp("fixtures/event_ufl_bowl.json"), Sport::FOOTBALL, 132262, b, "401857566"));
  CHECK(b.neutral_site && b.team_winner && !b.regular_season);
  CHECK_EQ(b.game_name, std::string("United Bowl"));

  // That overtime under way: "OT", never a clock.
  for (const char *detail : {"0:00 - OT", "15:00 - OT", "OT"}) {
    GameSnapshot g = ufl_overtime(detail, 17, 19);
    CHECK_EQ(clock_text(g), std::string("OT"));
    // No play to show: the network, not the clock row's word a second time.
    CHECK_EQ(status_text(g, o, ""), std::string("OT"));
    CHECK_EQ(status_text(g, quiet, ""), std::string("ESPN"));
    CHECK(football_shootout(g) && in_action(g, League::UFL));
    CHECK_EQ(ha_period_text(g), std::string("overtime"));
    CHECK(!field_strip(g, 128).valid);
  }
  CHECK_EQ(clock_text(ufl_overtime("End of OT", 17, 19)), std::string("End of OT"));
  // The NFL's (28) keeps its clock.
  GameSnapshot nfl = ufl_overtime("7:41 - OT", 17, 19, 28, "7:41");
  CHECK_EQ(clock_text(nfl), std::string("7:41 OT"));
  CHECK(!nfl.ufl && !football_shootout(nfl) && timeouts_known(nfl));

  // Each side's tries there are 2 points apiece.
  ScoreLog log;
  log.update(ufl_overtime("0:00 - OT", 17, 17), 1000);
  GameSnapshot ot = ufl_overtime("0:00 - OT", 17, 19);
  log.update(ot, 2000);
  log.update(ufl_overtime("0:00 - OT", 19, 19), 3000);
  // The winning one comes with the final.
  GameSnapshot won = ufl_overtime("Final/OT", 19, 21);
  won.state = GameState::POST;
  won.completed = true;
  log.update(won, 4000);
  auto lines = log.lines("401857550");
  CHECK_EQ(lines.size(), (size_t) 3);
  CHECK_EQ(lines[0], std::string("OT BHAM try, BHAM 19-17"));
  CHECK_EQ(lines[1], std::string("OT DAL try, DAL 19-19"));
  CHECK_EQ(lines[2], std::string("OT BHAM try, BHAM 21-19"));
  CHECK_EQ(decide_splash(ufl_overtime("0:00 - OT", 17, 17), ot, true).text, std::string("2-POINT!"));

  // A drive to the 3-point try. Down and distance show when they come.
  GameSnapshot g = ufl_read(0, 0, 2, "7:12");
  g.short_detail = "7:12 - 2nd";
  CHECK_EQ(status_text(g, o, ""), std::string("7:12 - 2nd"));
  g.down_distance = "3rd & 4 at DAL 31";
  CHECK_EQ(status_text(g, o, ""), std::string("3rd & 4 at DAL 31 | 7:12 - 2nd"));
  struct Read {
    int us, them;
    const char *clock;
    const char *splash, *banner, *play;
  };
  const Read reads[] = {
      {6, 0, "7:05", "TOUCHDOWN!", "DAL TD, 6-0", "touchdown"},
      {6, 0, "7:05", "", "", ""},
      {9, 0, "7:05", "3-POINT!", "", "three_point"},  // from the 8
      {9, 3, "3:10", "PHI FIELD GOAL", "PHI FG, 3-9", "field_goal"},
      {9, 9, "1:55", "PHI TOUCHDOWN", "PHI TD, 9-9", "touchdown"},
      {12, 9, "1:55", "3-POINT!", "", "three_point"},  // the defense ran the try back
      {16, 9, "0:12", "FIELD GOAL!", "DAL FG, 16-9", "field_goal"},  // from 60 yards
      {25, 9, "0:04", "TOUCHDOWN!", "DAL TD, 25-9", "touchdown"},  // with its try
      {28, 9, "0:01", "FIELD GOAL!", "DAL FG, 28-9", "field_goal"},
      {34, 9, "0:01", "TOUCHDOWN!", "DAL TD, 34-9", "touchdown"},
      {36, 9, "0:01", "2-POINT!", "", "two_point"},
  };
  ScoreLog sl;
  HaTracker ha;
  GameSnapshot prev = ufl_read(0, 0, 2, "7:12");
  sl.update(prev, 0);
  sf(ha.update(prev, false));
  uint32_t ms = 0;
  for (const Read &r : reads) {
    GameSnapshot cur = ufl_read(r.us, r.them, 2, r.clock);
    read_try(prev, cur);
    CHECK_EQ(decide_splash(prev, cur, true).text, std::string(r.splash));
    CHECK_EQ(fav_score_banner(prev, cur, true), std::string(r.banner));
    auto e = sf(ha.update(cur, false));
    CHECK(e.size() == (*r.play != '\0' ? 1u : 0u) && (e.empty() || e[0].play == r.play));
    sl.update(cur, ms += 10000);
    prev = cur;
  }
  const std::vector<std::string> want = {"Q2 7:05 DAL TD, DAL 9-0",   "Q2 3:10 PHI FG, PHI 3-9",
                                         "Q2 1:55 PHI TD, PHI 9-9",   "Q2 1:55 DAL FG, DAL 12-9",
                                         "Q2 0:12 DAL FG, DAL 16-9",  "Q2 0:04 DAL TD, DAL 25-9",
                                         "Q2 0:01 DAL FG, DAL 28-9",  "Q2 0:01 DAL TD, DAL 36-9"};
  lines = sl.lines("401");
  CHECK_EQ(lines.size(), want.size());
  for (size_t i = 0; i < want.size() && i < lines.size(); i++) {
    CHECK_EQ(lines[i], want[i]);
    if (lines[i] != want[i])
      printf("  %s\n", lines[i].c_str());
  }
  // The other side off, and in the neutral modes.
  GameSnapshot td = ufl_read(0, 6, 2, "7:05"), t3 = ufl_read(0, 9, 2, "7:05");
  read_try(ufl_read(0, 0, 2, "7:05"), td);
  read_try(td, t3);
  CHECK(decide_splash(td, t3, false).text.empty());
  CHECK_EQ(decide_splash(td, t3, true, true).text, std::string("PHI 3-POINT"));
  // The same points in the NFL: no 3-point try, no 4-point field goal.
  td.ufl = t3.ufl = false;
  read_try(td, t3);
  CHECK_EQ(decide_splash(td, t3, true).text, std::string("PHI FIELD GOAL"));
  t3.opp_score = 10;
  CHECK_EQ(decide_splash(td, t3, true).text, std::string("PHI SCORE"));

  // One score is 9 points here, 8 anywhere else.
  CHECK(live_interest(lg(League::UFL, 9, 0, 4, 100)) > live_interest(lg(League::UFL, 10, 0, 4, 100)));
  CHECK_EQ(live_interest(lg(League::UFL, 9, 0, 4, 100)), live_interest(lg(League::NFL, 8, 0, 4, 100)));
  CHECK_EQ(live_interest(lg(League::NFL, 9, 0, 4, 100)), live_interest(lg(League::NFL, 10, 0, 4, 100)));
  GameSnapshot late = ufl_read(20, 11, 4, "1:30");
  CHECK(in_action(late, League::UFL) && !in_action(late, League::NFL));
  late.display_clock = "2:30";
  CHECK(!in_action(late, League::UFL));

  // Birmingham's 2026, 4-6, and nothing to come: ESPN had no 2027 schedule.
  SeasonRead r;
  CHECK(parse_season_str(slurp("fixtures/schedule_ufl_bham.json"), kStallions, r));
  CHECK_EQ(season_record(r, Sport::FOOTBALL, ""), std::string("4-6"));
  std::vector<Upcoming> up;
  CHECK(parse_upcoming_str(slurp("fixtures/schedule_ufl_bham.json"), kStallions, 4, up));
  CHECK(up.empty());
  Schedule s;
  parse_team_str(slurp("fixtures/team_ufl_bham.json"), s);
  CHECK(s.event_id.empty());
  // Its box score comes with no player in it.
  GameLeaders gl;
  parse_summary_str(slurp("fixtures/summary_ufl_ot.json"), Sport::FOOTBALL, kStallions, "401857550", LeadersStage::FINAL,
                    gl);
  CHECK(!gl.any());
}
#endif

// A score that reads lower: an old copy from ESPN, or one taken off on review.
// Each read has its own number, as fetch_game_ gives them; the same snapshot
// again is a redraw.
static void test_score_log_back() {
  constexpr uint32_t kHold = kScoreBackHoldMs;
  struct Reads {
    ScoreLog log;
    GameSnapshot last;
    uint32_t no{0};
    void read(GameSnapshot g, uint32_t ms) {
      g.read_no = ++no;
      last = g;
      log.update(last, ms);
    }
    void redraw(uint32_t from, uint32_t to) {
      for (uint32_t ms = from; ms <= to; ms += 5000)
        log.update(last, ms);
    }
    std::string all() const {
      std::string out;
      for (const auto &l : log.lines("401"))
        out += (out.empty() ? "" : " | ") + l;
      return out;
    }
  };
  auto ball = [](int us, int them, const char *half, int outs, int value = 0, uint32_t team = 0,
                 const char *text = "") {
    GameSnapshot g = log_read(us, them, 1, "0:00", "", value, team, "", 0, text);
    g.sport = Sport::BASEBALL;
    g.short_detail = std::string(half) + " 1st";
    g.mlb.outs = (int8_t) outs;
    return g;
  };
  const std::string homer = "T1 N1 homered, DAL 3-0", both = homer + " | B1 PHI 7 runs, PHI 7-3";
  {  // One old copy, then no read for longer than the hold
    Reads r;
    r.read(ball(0, 0, "Top", 1), 0);
    r.read(ball(3, 0, "Top", 1, 3, 6, "N1 homered."), 10000);
    r.read(ball(0, 0, "Top", 1), 20000);
    r.redraw(25000, 20000 + 2 * kHold);
    CHECK_EQ(r.all(), homer);
    r.read(ball(3, 7, "Bot", 0), 30000 + 2 * kHold);
    CHECK_EQ(r.all(), both);
  }
  {  // The old copy read again and again, for ten minutes
    Reads r;
    r.read(ball(0, 0, "Top", 1), 0);
    r.read(ball(3, 0, "Top", 1, 3, 6, "N1 homered."), 10000);
    for (uint32_t ms = 20000; ms < 620000; ms += 15000)
      r.read(ball(0, 0, "Top", 1), ms);
    CHECK_EQ(r.all(), homer);
    r.read(ball(3, 7, "Bot", 0), 620000);
    CHECK_EQ(r.all(), both);
  }
  {  // The homer really taken off: the inning goes on without it
    Reads r;
    r.read(ball(0, 0, "Top", 1), 0);
    r.read(ball(3, 0, "Top", 1, 3, 6, "N1 homered."), 10000);
    r.read(ball(0, 0, "Top", 1), 60000);
    r.read(ball(0, 0, "Top", 2), 60000 + kHold - 1);
    CHECK_EQ(r.all(), homer);
    r.redraw(60000 + kHold, 60000 + 2 * kHold);
    CHECK_EQ(r.all(), homer);  // redraws of that one read don't settle it
    r.read(ball(0, 0, "Mid", 3), 70000 + 2 * kHold);
    CHECK_EQ(r.all(), std::string(""));
  }
  {  // A live game's one read of 0-0 with the clock moved on (PHI at BUF, October 21, 2026)
    Reads r;
    auto ice = [](int us, const char *clock, int value = 0) {
      GameSnapshot g = log_read(us, 0, 1, clock, "Goal", value, 6, "S. Crosby");
      g.sport = Sport::HOCKEY;
      return g;
    };
    r.read(ice(0, "12:00"), 0);
    r.read(ice(1, "11:30", 1), 10000);
    r.read(ice(0, "9:40"), 130000);
    r.redraw(135000, 130000 + 2 * kHold);
    r.read(ice(1, "9:20"), 140000 + 2 * kHold);
    CHECK_EQ(r.all(), std::string("P1 11:30 Crosby goal, DAL 1-0"));
  }
  {  // Taken off, a field goal instead, and the other side scores, all inside the hold
    Reads r;
    r.read(log_read(20, 17, 4, "9:54"), 0);
    r.read(log_read(26, 17, 4, "8:50", "Rushing Touchdown", 6, 6, "J. Williams", 1), 10000);
    r.read(log_read(20, 17, 4, "8:50"), 40000);
    r.read(log_read(23, 17, 4, "8:10", "Field Goal Good", 3, 6, "B. Aubrey", 22), 60000);
    r.read(log_read(20, 17, 4, "8:50"), 70000);  // an old copy, from before the field goal
    r.read(log_read(23, 24, 4, "7:55", "Kickoff Return Touchdown", 7, 21, "K. Turpin", 98), 90000);
    r.read(log_read(23, 24, 4, "7:30"), 40000 + kHold);
    CHECK_EQ(r.all(), std::string("Q4 8:10 Aubrey 22 yd FG, DAL 23-17 | Q4 7:55 Turpin 98 yd kickoff return, PHI 24-23"));
  }
  {  // An old copy of the touchdown that was taken off, once that has settled
    const std::string fg = "Q4 8:10 Aubrey 22 yd FG, DAL 3-0", fg2 = fg + " | Q4 2:00 Aubrey 40 yd FG, DAL 6-0";
    for (bool replaced : {false, true}) {
      auto play = [](GameSnapshot g, int64_t id) {
        g.play_id = id;
        return g;
      };
      const GameSnapshot td = play(log_read(6, 0, 4, "8:50", "Rushing Touchdown", 6, 6, "J. Williams", 1), 4010);
      const int us = replaced ? 3 : 0;
      Reads r;
      r.read(play(log_read(0, 0, 4, "9:54"), 4000), 0);
      r.read(td, 10000);
      r.read(play(log_read(0, 0, 4, "8:45"), 4011), 40000);
      if (replaced)
        r.read(play(log_read(3, 0, 4, "8:10", "Field Goal Good", 3, 6, "B. Aubrey", 22), 4020), 60000);
      r.read(play(log_read(us, 0, 4, "7:30"), 4030), 40000 + kHold);
      CHECK_EQ(r.all(), replaced ? fg : std::string(""));
      r.read(td, 50000 + kHold);
      CHECK_EQ(r.all(), replaced ? fg : std::string(""));
      if (!replaced)
        continue;
      // A real score next, at the old copy's 6-0
      r.read(play(log_read(6, 0, 4, "2:00", "Field Goal Good", 3, 6, "B. Aubrey", 40), 4090), 60000 + kHold);
      CHECK_EQ(r.all(), fg2);
    }
  }
  {  // Time put back past where it settled: a later play's score still counts
    Reads r;
    auto play = [](GameSnapshot g, int64_t id) {
      g.play_id = id;
      return g;
    };
    r.read(play(log_read(0, 0, 4, "9:54"), 4000), 0);
    r.read(play(log_read(6, 0, 4, "8:50", "Rushing Touchdown", 6, 6, "J. Williams", 1), 4010), 10000);
    r.read(play(log_read(0, 0, 4, "8:45"), 4011), 40000);
    r.read(play(log_read(0, 0, 4, "7:30"), 4030), 40000 + kHold);
    r.read(play(log_read(3, 0, 4, "7:36", "Field Goal Good", 3, 6, "B. Aubrey", 22), 4040), 50000 + kHold);
    CHECK_EQ(r.all(), std::string("Q4 7:36 Aubrey 22 yd FG, DAL 3-0"));
  }
  const std::string run = "Q1 7:12 Williams 1 yd run, DAL 7-0";
  for (bool settled : {false, true}) {  // A good extra point wiped out by a flag, then kicked again
    Reads r;
    r.read(log_read(0, 0, 1, "9:00"), 0);
    r.read(log_read(6, 0, 1, "7:12", "Rushing Touchdown", 6, 6, "J. Williams", 1), 10000);
    r.read(log_read(7, 0, 1, "7:12", "Extra Point Good", 1, 6), 40000);
    r.read(log_read(6, 0, 1, "7:12", "Penalty", 0, 6), 50000);
    if (settled)
      r.redraw(55000, 50000 + 2 * kHold);
    r.read(log_read(7, 0, 1, "7:12", "Extra Point Good", 1, 6), 60000 + (settled ? 2 * kHold : 0));
    CHECK_EQ(r.all(), run);
    r.read(log_read(7, 0, 1, "7:05", "Kickoff", 0, 6), 90000 + 2 * kHold);
    CHECK_EQ(r.all(), run);
  }
  {  // The same after a touchdown that replaced one taken off
    Reads r;
    r.read(log_read(0, 0, 1, "9:00"), 0);
    r.read(log_read(8, 0, 1, "8:00"), 10000);
    r.read(log_read(0, 0, 1, "7:50"), 30000);
    r.read(log_read(6, 0, 1, "7:12", "Rushing Touchdown", 6, 6, "J. Williams", 1), 40000);
    r.read(log_read(7, 0, 1, "7:12", "Extra Point Good", 1, 6), 60000);
    r.read(log_read(6, 0, 1, "7:12", "Penalty", 0, 6), 70000);
    r.read(log_read(7, 0, 1, "7:12", "Extra Point Good", 1, 6), 80000);
    r.read(log_read(7, 0, 1, "7:05", "Kickoff", 0, 6), 40000 + kHold);
    CHECK_EQ(r.all(), run);
  }
  // A touchdown taken off and another on the next snap, each read with its play
  // id: us, clock, type, points, who, id.
  struct Play {
    int us;
    const char *clock, *type;
    int value;
    const char *who;
    int64_t id;
  };
  auto plays = [](std::initializer_list<Play> list) {
    Reads r;
    for (const Play &p : list) {
      GameSnapshot g = log_read(p.us, 0, 1, p.clock, p.type, p.value, 6, p.who, 1);
      g.play_id = p.id;
      r.read(g, r.no * 30000);
    }
    return r.all();
  };
  const char *kTd = "Rushing Touchdown", *kXp = "Extra Point Good";
  const Play before{0, "9:00", "Rush", 0, "", 1}, first{6, "8:50", kTd, 6, "J. Williams", 2};
  const std::string again = "Q1 8:45 Prescott 1 yd run, DAL 7-0", kept = "Q1 8:50 Williams 1 yd run, DAL 7-0";
  CHECK_EQ(plays({before, first, {0, "8:50", "Rush", 0, "", 2}, {6, "8:45", kTd, 6, "D. Prescott", 3},
                  {7, "8:45", kXp, 1, "B. Aubrey", 4}}), again);
  // With its extra point in the same read, and with time put back on the clock
  CHECK_EQ(plays({before, first, {0, "8:50", "Rush", 0, "", 2}, {7, "8:45", kTd, 7, "D. Prescott", 3}}), again);
  CHECK_EQ(plays({before, first, {0, "8:55", "Rush", 0, "", 2}, {6, "8:45", kTd, 6, "D. Prescott", 3},
                  {7, "8:45", kXp, 1, "B. Aubrey", 4}}), again);
  // The same with college football's negative play ids
  CHECK_EQ(plays({before, {6, "8:50", kTd, 6, "J. Williams", -20}, {0, "8:55", "Rush", 0, "", -20},
                  {6, "8:45", kTd, 6, "D. Prescott", -30}, {7, "8:45", kXp, 1, "B. Aubrey", -40}}), again);
  // An old copy, then the same touchdown with its clock put right
  CHECK_EQ(plays({before, first, before, {6, "8:45", kTd, 6, "J. Williams", 2}, {7, "8:45", kXp, 1, "B. Aubrey", 4}}),
           kept);
  // An old copy of the first read's own score, then that score again
  CHECK_EQ(plays({first, {0, "8:50", "Rush", 0, "", 1}, first}), std::string(""));
  CHECK_EQ(plays({first, before, before, before, before, before, first}), std::string(""));
  // An old copy from before the extra point, after the field goal that replaced
  // the touchdown, then a second field goal to the same score
  CHECK_EQ(plays({before, first, {7, "8:50", kXp, 1, "B. Aubrey", 3}, {0, "8:50", "Rush", 0, "", 4},
                  {3, "8:10", "Field Goal Good", 3, "B. Aubrey", 5}, first,
                  {6, "7:10", "Field Goal Good", 3, "B. Aubrey", 6}, {6, "7:00", "Rush", 0, "", 7}}),
           std::string("Q1 8:10 Aubrey 1 yd FG, DAL 3-0 | Q1 7:10 Aubrey 1 yd FG, DAL 6-0"));
  {  // The other side's touchdown, already logged, is no second one for DAL when its own comes back
    for (int k = 0; k < 4; k++) {
      const bool swapped = k & 1;      // the same game read from PHI's side
      const int64_t id = k & 2 ? 0 : 3;  // and ESPN naming PHI's play only at the second read of it
      Reads r;
      auto read = [&](int us, int them, const char *clock, const char *type, int value, uint32_t team, const char *who,
                      int64_t id) {
        GameSnapshot g = log_read(us, them, 1, clock, type, value, team, who, 1);
        g.play_id = id;
        if (swapped) {
          std::swap(g.team_score, g.opp_score);
          std::swap(g.team_abbr, g.opp_abbr);
          std::swap(g.team_id, g.opp_id);
        }
        r.read(g, r.no * 20000);
      };
      read(0, 0, "9:00", "Rush", 0, 6, "", 1);
      read(6, 0, "8:50", kTd, 6, 6, "J. Williams", 2);
      read(0, 0, "8:50", "Rush", 0, 6, "", 2);
      read(0, 6, "8:40", kTd, 6, 21, "J. Hurts", id);
      read(6, 6, "8:40", kTd, 6, 21, "J. Hurts", 3);
      CHECK_EQ(r.all(), std::string("Q1 8:50 Williams 1 yd run, DAL 6-0 | Q1 8:40 Hurts 1 yd run, PHI 6-6"));
    }
  }
  // The second touchdown's extra point comes under its own play id
  CHECK_EQ(plays({before, first, {7, "8:50", kXp, 1, "B. Aubrey", 3}, {0, "8:50", "Rush", 0, "", 4},
                  {6, "8:45", kTd, 6, "D. Prescott", 5}, {7, "8:45", kTd, 7, "D. Prescott", 5}}), again);
  {  // An old copy of the touchdown that came off, after the field goal that replaced it
    Reads r;
    r.read(log_read(20, 17, 4, "9:54"), 0);
    const GameSnapshot td = log_read(26, 17, 4, "8:50", "Rushing Touchdown", 6, 6, "J. Williams", 1);
    r.read(td, 10000);
    r.read(log_read(20, 17, 4, "8:50"), 40000);
    r.read(log_read(23, 17, 4, "8:10", "Field Goal Good", 3, 6, "B. Aubrey", 22), 60000);
    r.read(td, 70000);
    r.read(log_read(23, 17, 4, "7:30"), 40000 + kHold);
    CHECK_EQ(r.all(), std::string("Q4 8:10 Aubrey 22 yd FG, DAL 23-17"));
  }
  {  // A homer read with no outs, then old copies that have them
    Reads r;
    r.read(ball(0, 0, "Top", 1), 0);
    r.read(ball(3, 0, "Top", -1, 3, 6, "N1 homered."), 10000);
    for (uint32_t ms = 20000; ms < 200000; ms += 15000)
      r.read(ball(0, 0, "Top", 1), ms);
    CHECK_EQ(r.all(), homer);
  }
  for (bool completed : {true, false}) {  // First seen on a final and taken off there; a game stopped early waits
    Reads r;
    r.read(log_read(14, 7, 4, "0:10"), 0);
    GameSnapshot fin = log_read(17, 7, 4, "0:00", "Field Goal Good", 3, 6, "B. Aubrey", 40);
    fin.state = GameState::POST;
    fin.completed = completed;
    r.read(fin, 10000);
    fin.team_score = 14;
    r.read(fin, 20000);
    r.redraw(25000, 20000 + kHold);
    CHECK_EQ(r.log.lines("401").size(), (size_t) (completed ? 0 : 1));
  }
  {  // Taken off as the half ends, and as the game does: a final needs no second read
    Reads r;
    r.read(log_read(0, 0, 2, "0:20"), 0);
    r.read(log_read(6, 0, 2, "0:00", "Passing Touchdown", 6, 6, "B. Smith", 12), 10000);
    GameSnapshot half = log_read(0, 0, 2, "0:00");
    half.short_detail = "Halftime";
    r.read(half, 60000);
    CHECK_EQ(r.log.lines("401").size(), (size_t) 1);
    r.read(half, 60000 + kHold);
    CHECK_EQ(r.all(), std::string(""));
    r.read(log_read(3, 0, 4, "0:04", "Field Goal Good", 3, 6, "B. Aubrey", 40), 400000);
    GameSnapshot fin = log_read(0, 0, 4, "0:00");
    fin.state = GameState::POST;
    fin.completed = true;
    r.read(fin, 420000);
    r.redraw(425000, 420000 + kHold - 5000);
    CHECK_EQ(r.log.lines("401").size(), (size_t) 1);
    r.redraw(420000 + kHold, 420000 + kHold);
    CHECK_EQ(r.all(), std::string(""));
  }
  // The other favorite's card takes the read's number with its score.
  GameSnapshot a = log_read(3, 0, 1, "9:00"), b;
  a.read_no = 7;
  a.mlb.outs = 2;
  read_other_side(a, b);
  CHECK_EQ(b.read_no, (uint32_t) 7);
  CHECK_EQ((int) b.mlb.outs, 2);
}

static void test_score_log() {
  CHECK_EQ(espn::detail::last_name("J. Grier"), std::string("Grier"));
  CHECK_EQ(espn::detail::last_name("O. Mabson II"), std::string("Mabson II"));
  CHECK_EQ(espn::detail::last_name("G.Kittle"), std::string("Kittle"));
  CHECK_EQ(espn::detail::pass_target("(Shotgun) B.Purdy pass short left to G.Kittle for 11 yards, TOUCHDOWN."),
           std::string("Kittle"));
  CHECK_EQ(espn::detail::pass_target("(00:38) No Huddle-Shotgun #17 J.Kohl pass complete short right to #4 J.Resar "
                               "caught at FIU31, for 6 yards"),
           std::string("Resar"));
  CHECK_EQ(espn::detail::pass_target("#13 J.Grier rush left for 28 yards gain to the MNE00 TOUCHDOWN"), std::string(""));

  ScoreLog log;
  // The first read of a game logs nothing; repeats add nothing.
  log.update(log_read(0, 0, 1, "15:00"));
  log.update(log_read(0, 0, 1, "15:00"));
  CHECK(log.lines("401").empty());
  // A touchdown pass seen as the last play, then the extra point finishes its line
  log.update(log_read(6, 0, 1, "7:12", "Passing Touchdown", 6, 6, "B. Smith", 12,
                      "(Shotgun) D.Prescott pass short right to C.Lamb for 12 yards, TOUCHDOWN."));
  log.update(log_read(6, 0, 1, "7:12", "Passing Touchdown", 6, 6, "B. Smith", 12));
  CHECK_EQ(log.lines("401").size(), (size_t) 1);
  CHECK_EQ(log.lines("401")[0], std::string("Q1 7:12 Lamb 12 yd pass, DAL 6-0"));
  log.update(log_read(7, 0, 1, "7:12", "Extra Point Good", 1, 6, "B. Aubrey"));
  CHECK_EQ(log.lines("401").size(), (size_t) 1);
  CHECK_EQ(log.lines("401")[0], std::string("Q1 7:12 Lamb 12 yd pass, DAL 7-0"));
  // Their field goal; a touchdown run with the try already in (NFL text)
  log.update(log_read(7, 3, 2, "11:02", "Field Goal Good", 3, 21, "J. Elliott", 48));
  log.update(log_read(7, 10, 2, "3:40", "Rushing Touchdown", 7, 21, "S. Barkley", 28));
  // A read that missed the play: the score alone
  log.update(log_read(14, 10, 3, "9:00", "Kickoff", 0, 21));
  // Both sides between reads: neither is described
  log.update(log_read(17, 12, 4, "5:00", "Safety", 2, 6));
  // A safety right after a touchdown does not finish the touchdown's line
  log.update(log_read(23, 12, 4, "4:00", "Rushing Touchdown", 6, 6, "J. Williams", 1));
  log.update(log_read(23, 14, 4, "3:50", "Safety", 2, 21, "N. Smith"));
  // Overtime, and a final whose score came with it
  GameSnapshot fin = log_read(26, 14, 5, "6:01", "Field Goal Good", 3, 6, "B. Aubrey", 33);
  fin.state = GameState::POST;
  log.update(fin);
  std::vector<std::string> l = log.lines("401");
  CHECK_EQ(l.size(), (size_t) 9);
  if (l.size() == 9) {
    CHECK_EQ(l[1], std::string("Q2 11:02 Elliott 48 yd FG, PHI 3-7"));
    CHECK_EQ(l[2], std::string("Q2 3:40 Barkley 28 yd run, PHI 10-7"));
    CHECK_EQ(l[3], std::string("Q3 9:00 DAL TD, DAL 14-10"));
    CHECK_EQ(l[4], std::string("Q4 5:00 DAL FG, DAL 17-12"));
    CHECK_EQ(l[5], std::string("Q4 5:00 PHI safety, PHI 12-17"));
    CHECK_EQ(l[6], std::string("Q4 4:00 Williams 1 yd run, DAL 23-12"));
    CHECK_EQ(l[7], std::string("Q4 3:50 Safety, PHI 14-23"));
    CHECK_EQ(l[8], std::string("OT 6:01 Aubrey 33 yd FG, DAL 26-14"));
  }

  // A field goal blocked and run back is a touchdown, as in Rams at Eagles on
  // September 21, 2025 (ESPN's type, points, yards and text). A made one still
  // reads FG.
  {
    ScoreLog bfg;
    bfg.update(log_read(26, 27, 4, "1:51"));
    bfg.update(log_read(26, 30, 4, "1:50", "Field Goal Good", 3, 21, "J. Elliott", 38));
    bfg.update(log_read(26, 36, 4, "0:03", "Blocked Field Goal", 6, 21, "J. Karty", 61,
                        "Jordan Davis 61 Yd Return of Blocked Field Goal "));
    std::vector<std::string> b = bfg.lines("401");
    CHECK_EQ(b.size(), (size_t) 2);
    CHECK_EQ(b[0], std::string("Q4 1:50 Elliott 38 yd FG, PHI 30-26"));
    CHECK_EQ(b[1], std::string("Q4 0:03 Davis 61 yd blocked FG return, PHI 36-26"));
    // Two scores between reads, the last a made field goal: still a field goal.
    bfg.update(log_read(29, 36, 5, "9:00", "Field Goal Good", 3, 6, "B. Aubrey", 50));
    bfg.update(log_read(29, 46, 5, "2:00", "Field Goal Good", 3, 21, "J. Elliott", 20));
    b = bfg.lines("401");
    CHECK_EQ(b.back(), std::string("OT 2:00 Elliott 20 yd FG, PHI 46-29"));
    // Text that doesn't say who ran it back: no name, as the one ESPN gives may
    // be the kicker's
    GameSnapshot ret = log_read(26, 36, 4, "0:03", "Blocked Field Goal", 6, 21, "J. Karty", 61,
                                "J.Karty 44 yard field goal is BLOCKED, TOUCHDOWN.");
    CHECK_EQ(espn::detail::football_score_play(ret), std::string("blocked FG return"));
    ret.last_play = "";
    CHECK_EQ(espn::detail::football_score_play(ret), std::string("blocked FG return"));
    ret.last_play = "Davis 61 Yd Return of Blocked Field Goal";
    CHECK_EQ(espn::detail::football_score_play(ret), std::string("blocked FG return"));
    ret.last_play = " Yd Return of ";
    CHECK_EQ(espn::detail::football_score_play(ret), std::string("blocked FG return"));
    // Short, and run back the length of the field
    GameSnapshot miss = log_read(0, 6, 1, "7:00", "Missed Field Goal Return Touchdown", 6, 21, "J. Davis", 109);
    CHECK_EQ(espn::detail::football_score_play(miss), std::string("missed FG return"));
    // The play listed under the kicker's team: a touchdown for the side that scored
    ScoreLog kicker;
    kicker.update(log_read(26, 30, 4, "0:10"));
    kicker.update(log_read(26, 36, 4, "0:03", "Blocked Field Goal", 6, 6, "J. Karty", 61));
    CHECK_EQ(kicker.lines("401").back(), std::string("Q4 0:03 PHI TD, PHI 36-26"));
  }

  // A second game, then a third: the first is forgotten, the second kept
  GameSnapshot other = log_read(0, 0, 1, "15:00");
  other.event_id = "402";
  log.update(other);
  other.team_score = 3;
  log.update(other);
  CHECK_EQ(log.lines("402").size(), (size_t) 1);
  CHECK_EQ(log.lines("401").size(), (size_t) 9);
  GameSnapshot third = other;
  third.event_id = "403";
  log.update(third);
  CHECK(log.lines("401").empty());
  CHECK_EQ(log.lines("402").size(), (size_t) 1);
  // A final read for the first time (the finals rotation) takes no slot
  GameSnapshot rot = other;
  rot.event_id = "404";
  rot.state = GameState::POST;
  log.update(rot);
  CHECK_EQ(log.lines("402").size(), (size_t) 1);
  // The same game from the other side (two favorites) keeps its scores straight
  GameSnapshot flip = other;
  std::swap(flip.team_abbr, flip.opp_abbr);
  std::swap(flip.team_score, flip.opp_score);
  std::swap(flip.team_id, flip.opp_id);
  log.update(flip);
  CHECK_EQ(log.lines("402").size(), (size_t) 1);
  // Only the latest twelve lines stay
  for (int i = 1; i <= 14; i++) {
    other.team_score = 3 + 3 * i;
    log.update(other);
  }
  l = log.lines("402");
  CHECK_EQ(l.size(), ScoreLog::kLines);
  CHECK_EQ(l.back(), std::string("Q1 15:00 DAL FG, DAL 45-0"));

  // Hockey: the scorer when the last play is the goal; the shootout
  ScoreLog hl;
  GameSnapshot hk = log_read(0, 0, 1, "20:00");
  hk.sport = Sport::HOCKEY;
  hl.update(hk);
  hk.team_score = 1;
  hk.period = 2;
  hk.display_clock = "12:04";
  hk.play_type = "Goal";
  hk.play_value = 1;
  hk.play_team = 6;
  hk.play_athlete = "S. Crosby";
  hl.update(hk);
  hk.opp_score = 1;
  hk.period = 3;
  hk.display_clock = "1:10";
  hk.play_value = 0;
  hl.update(hk);
  hk.team_score = 2;
  hk.period = 5;
  hk.state = GameState::POST;
  hl.update(hk);
  l = hl.lines("401");
  CHECK_EQ(l.size(), (size_t) 3);
  if (l.size() == 3) {
    CHECK_EQ(l[0], std::string("P2 12:04 Crosby goal, DAL 1-0"));
    CHECK_EQ(l[1], std::string("P3 1:10 PHI goal, PHI 1-1"));
    CHECK_EQ(l[2], std::string("SO DAL wins shootout, DAL 2-1"));
  }

  // Several goals in one read: each has the score it made
  auto goals = [](int us, int them, int us2, int them2, int period, uint32_t team, const char *who,
                  GameState state = GameState::IN) {
    ScoreLog gl;
    GameSnapshot h = log_read(us, them, period, "8:15");
    h.sport = Sport::HOCKEY;
    gl.update(h);
    h.team_score = us2;
    h.opp_score = them2;
    h.display_clock = "7:40";
    h.state = state;
    h.play_value = team != 0 ? 1 : 0;
    h.play_team = team;
    h.play_athlete = who;
    gl.update(h);
    std::string all;
    for (const auto &line : gl.lines("401"))
      all += (all.empty() ? "" : " | ") + line;
    return all;
  };
  CHECK_EQ(goals(0, 0, 1, 1, 2, 21, "M. Michkov"), std::string("P2 DAL goal, DAL 1-0 | P2 7:40 Michkov goal, PHI 1-1"));
  CHECK_EQ(goals(0, 0, 1, 1, 2, 6, "J. Robertson"),
           std::string("P2 PHI goal, PHI 1-0 | P2 7:40 Robertson goal, DAL 1-1"));
  CHECK_EQ(goals(1, 2, 3, 2, 3, 6, "J. Robertson"),
           std::string("P3 DAL goal, DAL 2-2 | P3 7:40 Robertson goal, DAL 3-2"));
  // One each and nothing says which was first (college has no last play), or
  // one each before the latest: only the last of them has a score.
  CHECK_EQ(goals(0, 0, 1, 1, 2, 0, ""), std::string("P2 DAL goal | P2 PHI goal, PHI 1-1"));
  CHECK_EQ(goals(0, 0, 2, 1, 2, 6, "J. Robertson"),
           std::string("P2 DAL goal | P2 PHI goal, PHI 1-1 | P2 7:40 Robertson goal, DAL 2-1"));
  // The tying goal and the shootout's in one read, and a tying goal alone
  CHECK_EQ(goals(2, 3, 4, 3, 5, 0, "", GameState::POST), std::string("DAL goal, DAL 3-3 | SO DAL wins shootout, DAL 4-3"));
  CHECK_EQ(goals(2, 2, 3, 4, 5, 0, "", GameState::POST), std::string("DAL goal | PHI goal, PHI 3-3 | SO PHI wins shootout, PHI 4-3"));
  CHECK_EQ(goals(2, 3, 3, 3, 5, 0, ""), std::string("DAL goal, DAL 3-3"));
  // A score that can't be is one line, not a line a goal
  CHECK_EQ(goals(0, 0, 2000000000, 0, 2, 0, ""), std::string("P2 DAL scores, DAL 2000000000-0"));

  // Baseball: ESPN's play text, trimmed, with the half inning
  ScoreLog bl;
  GameSnapshot b = log_read(0, 0, 6, "0:00");
  b.sport = Sport::BASEBALL;
  b.short_detail = "Top 6th";
  bl.update(b);
  b.team_score = 2;
  b.play_value = 2;
  b.play_team = 6;
  b.last_play = "Mesa Jr. homered to right center (401 feet), Caminero scored.";
  bl.update(b);
  b.opp_score = 1;
  b.short_detail = "Bot 6th";
  b.play_value = 0;
  bl.update(b);
  l = bl.lines("401");
  CHECK_EQ(l.size(), (size_t) 2);
  if (l.size() == 2) {
    CHECK_EQ(l[0], std::string("T6 Mesa Jr. homered to right center, Caminero scored, DAL 2-0"));
    CHECK_EQ(l[1], std::string("B6 PHI 1 run, PHI 1-2"));
  }

  // Basketball keeps no log
  ScoreLog nl;
  GameSnapshot n = log_read(0, 0, 1, "12:00");
  n.sport = Sport::BASKETBALL;
  nl.update(n);
  n.team_score = 2;
  nl.update(n);
  CHECK(nl.lines("401").empty());

  // An old copy of the document with a lower score logs nothing, and the
  // score after it isn't logged twice. A lower score that holds is a
  // correction, and the log counts on from it.
  ScoreLog st;
  st.update(log_read(0, 0, 1, "15:00"), 1000);
  st.update(log_read(7, 0, 1, "10:00", "Rushing Touchdown", 7, 6, "J. Williams", 3), 2000);
  st.update(log_read(0, 0, 1, "15:00"), 3000);
  st.update(log_read(7, 0, 1, "9:50", "Kickoff", 0, 21), 4000);
  CHECK_EQ(st.lines("401").size(), (size_t) 1);
  st.update(log_read(0, 0, 1, "9:00"), 5000);
  st.update(log_read(0, 0, 1, "8:00"), 5000 + kScoreBackHoldMs - 1);
  st.update(log_read(7, 0, 1, "8:00"), 5000 + kScoreBackHoldMs);
  CHECK_EQ(st.lines("401").size(), (size_t) 1);  // never taken: the old copy went away
  st.update(log_read(0, 0, 1, "7:00"), 200000);
  st.update(log_read(0, 0, 1, "7:00"), 200000 + kScoreBackHoldMs);
  st.update(log_read(3, 0, 1, "6:00", "Field Goal Good", 3, 6, "B. Aubrey", 40), 300000);
  l = st.lines("401");
  CHECK_EQ(l.size(), (size_t) 1);  // the touchdown was taken off for good
  if (l.size() == 1)
    CHECK_EQ(l[0], std::string("Q1 6:00 Aubrey 40 yd FG, DAL 3-0"));
  // Held across the millis() wrap too.
  ScoreLog wrap;
  wrap.update(log_read(0, 0, 1, "15:00"), 0xFFFFFFFFu - 5000);
  wrap.update(log_read(7, 0, 1, "10:00"), 0xFFFFFFFFu - 4000);
  wrap.update(log_read(0, 0, 1, "15:00"), 0xFFFFFFFFu - 3000);
  wrap.update(log_read(0, 0, 1, "15:00"), 10000);
  wrap.update(log_read(7, 0, 1, "9:50"), 11000);
  CHECK_EQ(wrap.lines("401").size(), (size_t) 1);

  // A touchdown overturned after 30 s, then a field goal 40 s later, inside
  // the 90 s: once they're up, the field goal is there and the touchdown
  // isn't. The other side's scores stay, the one that came in between too.
  ScoreLog ov;
  ov.update(log_read(20, 10, 4, "11:00"), 0);
  ov.update(log_read(20, 16, 4, "10:00", "Passing Touchdown", 6, 21, "J. Hurts", 12), 1000);
  ov.update(log_read(20, 17, 4, "10:00", "Extra Point Good", 1, 21), 5000);
  ov.update(log_read(26, 17, 4, "8:50", "Rushing Touchdown", 6, 6, "J. Williams", 1), 10000);
  ov.update(log_read(20, 17, 4, "8:50"), 40000);
  ov.update(log_read(23, 17, 4, "8:10", "Field Goal Good", 3, 6, "B. Aubrey", 22), 80000);
  CHECK_EQ(ov.lines("401").size(), (size_t) 2);  // still held: it could be an old copy
  ov.update(log_read(23, 17, 4, "8:10", "Field Goal Good", 3, 6, "B. Aubrey", 22), 130000);
  l = ov.lines("401");
  CHECK_EQ(l.size(), (size_t) 2);
  if (l.size() == 2) {
    CHECK_EQ(l[0], std::string("Q4 10:00 Hurts 12 yd pass, PHI 17-20"));
    CHECK_EQ(l[1], std::string("Q4 8:10 Aubrey 22 yd FG, DAL 23-17"));
  }
  // The field goal in the same read that takes the touchdown off, read from
  // the other side
  ScoreLog sides;
  sides.update(log_read(20, 17, 4, "9:54"), 0);
  sides.update(log_read(26, 17, 4, "8:50", "Rushing Touchdown", 6, 6, "J. Williams", 1), 10000);
  GameSnapshot from_phi = log_read(17, 23, 4, "8:10", "Field Goal Good", 3, 6, "B. Aubrey", 22);
  std::swap(from_phi.team_abbr, from_phi.opp_abbr);
  std::swap(from_phi.team_id, from_phi.opp_id);
  sides.update(from_phi, 70000);
  sides.update(from_phi, 70000 + kScoreBackHoldMs);
  l = sides.lines("401");
  CHECK_EQ(l.size(), (size_t) 1);
  if (l.size() == 1)
    CHECK_EQ(l[0], std::string("Q4 8:10 Aubrey 22 yd FG, DAL 23-17"));
  // Only the two-point try taken off: the touchdown stays, worth 6
  ScoreLog tr;
  tr.update(log_read(0, 7, 2, "5:00"), 0);
  tr.update(log_read(6, 7, 2, "4:10", "Rushing Touchdown", 6, 6, "J. Williams", 3), 10000);
  tr.update(log_read(8, 7, 2, "4:10", "Two Point Rush", 2, 6), 20000);
  tr.update(log_read(6, 7, 2, "4:10"), 40000);
  tr.update(log_read(6, 7, 2, "4:02"), 40000 + kScoreBackHoldMs);
  l = tr.lines("401");
  CHECK_EQ(l.size(), (size_t) 1);
  if (l.size() == 1)
    CHECK_EQ(l[0], std::string("Q2 4:10 Williams 3 yd run, DAL 6-7"));
  // A goal ruled out leaves no line
  ScoreLog go;
  GameSnapshot ice = log_read(1, 1, 3, "9:00");
  ice.sport = Sport::HOCKEY;
  go.update(ice, 0);
  ice.team_score = 2;
  go.update(ice, 10000);
  CHECK_EQ(go.lines("401").size(), (size_t) 1);
  ice.team_score = 1;
  go.update(ice, 60000);
  ice.display_clock = "8:12";
  go.update(ice, 60000 + kScoreBackHoldMs);
  CHECK(go.lines("401").empty());

  // A missed extra point: once the clock has moved on, a safety the reads
  // missed is a line of its own. A try a read missed still finishes its
  // touchdown's line.
  ScoreLog pt;
  pt.update(log_read(0, 0, 1, "15:00"));
  pt.update(log_read(6, 0, 1, "7:12", "Rushing Touchdown", 6, 6, "J. Williams", 1));
  pt.update(log_read(6, 0, 1, "7:12", "Extra Point No Good", 0, 6));
  pt.update(log_read(6, 0, 1, "7:05", "Kickoff", 0, 6));
  pt.update(log_read(8, 0, 2, "12:00", "Pass Incompletion", 0, 21));
  pt.update(log_read(14, 0, 3, "5:00", "Passing Touchdown", 6, 6, "B. Smith", 12));
  pt.update(log_read(15, 0, 3, "4:55", "Kickoff", 0, 6));
  l = pt.lines("401");
  CHECK_EQ(l.size(), (size_t) 3);
  if (l.size() == 3) {
    CHECK_EQ(l[0], std::string("Q1 7:12 Williams 1 yd run, DAL 6-0"));
    CHECK_EQ(l[1], std::string("Q2 12:00 DAL safety, DAL 8-0"));
    CHECK_EQ(l[2], std::string("Q3 5:00 Smith 12 yd pass, DAL 15-0"));
  }

  // College football from the third overtime (period 7) on: each side gets
  // one two-point play a period, so two points there are never a safety,
  // whether the read has the play or missed it.
  ScoreLog ot;
  ot.update(log_read(34, 34, 6, "0:00"));
  ot.update(log_read(34, 34, 7, "0:00"));
  ot.update(log_read(36, 34, 7, "0:00", "Two Point Rush", 2, 6, "", 0, "QB run for two-point conversion"));
  ot.update(log_read(36, 36, 7, "0:00", "Timeout", 0, 6));
  ot.update(log_read(38, 36, 8, "0:00", "Two Point Pass", 2, 6));
  l = ot.lines("401");
  CHECK_EQ(l.size(), (size_t) 3);
  if (l.size() == 3) {
    CHECK_EQ(l[0], std::string("3OT DAL 2-pt play, DAL 36-34"));
    CHECK_EQ(l[1], std::string("3OT PHI 2-pt play, PHI 36-36"));
    CHECK_EQ(l[2], std::string("4OT DAL 2-pt play, DAL 38-36"));
  }

  // A blocked extra point run back for two by the other side, and a safety
  // whose play has another type but says so in its text. The missed one
  // above ("Q2 12:00 DAL safety") stays a safety too.
  ScoreLog rb;
  rb.update(log_read(17, 20, 4, "9:54"));
  rb.update(log_read(17, 26, 4, "9:30", "Rushing Touchdown", 6, 21, "J. Hurts", 1));
  rb.update(log_read(19, 26, 4, "9:30", "Defensive 2pt Conversion", 2, 6, "D. Bland", 98,
                     "D.Bland recovered the blocked kick. DEFENSIVE TWO-POINT ATTEMPT. ATTEMPT SUCCEEDS."));
  rb.update(log_read(21, 26, 4, "5:00", "Sack", 2, 6, "M. Parsons", 0,
                     "J.Hurts sacked in End Zone for -7 yards (M.Parsons), SAFETY."));
  rb.update(log_read(23, 26, 4, "2:00", "Safety", 2, 6));
  l = rb.lines("401");
  CHECK_EQ(l.size(), (size_t) 4);
  if (l.size() == 4) {
    CHECK_EQ(l[1], std::string("Q4 9:30 DAL 2-pt play, DAL 19-26"));
    CHECK_EQ(l[2], std::string("Q4 5:00 DAL safety, DAL 21-26"));
    CHECK_EQ(l[3], std::string("Q4 2:00 Safety, DAL 23-26"));
  }

  // The ticker: headline and log after the first part
  CHECK_EQ(with_score_log("Final | DAL 5-2, PHI 4-3", "Cowboys win it", {"Q1 DAL TD, DAL 7-0"}),
           std::string("Final | Cowboys win it | Q1 DAL TD, DAL 7-0 | DAL 5-2, PHI 4-3"));
  CHECK_EQ(with_score_log("Halftime", "", {"Q1 DAL TD, DAL 7-0"}), std::string("Halftime | Q1 DAL TD, DAL 7-0"));
  CHECK_EQ(with_score_log("Final | X", "", {}), std::string("Final | X"));
  CHECK_EQ(with_score_log("Final", "Guimar\xc3\xa3" "es stunner", {}), std::string("Final | Guimaraes stunner"));
}

// Favorites' Jump to the action and the banner when another favorite scores.
static GameSnapshot live_snap(Sport sport, int period, const char *clock, int us, int them) {
  GameSnapshot g;
  g.valid = true;
  g.state = GameState::IN;
  g.event_id = "1";
  g.sport = sport;
  g.period = period;
  g.display_clock = clock;
  g.team_abbr = "KC";
  g.opp_abbr = "LV";
  g.team_score = us;
  g.opp_score = them;
  g.short_detail = std::string(clock) + " - " + std::to_string(period) + "th";
  return g;
}

// Favorites take over in Live games (favorites.h).
static LiveGame take_lg(League l, uint32_t away, uint32_t home, const char *id) {
  LiveGame g;
  g.league = (uint8_t) l;
  g.event_id = id;
  g.away_id = away;
  g.home_id = home;
  return g;
}

static void test_take_over() {
  // Cowboys, Mavericks, Stars: ids are per league, so NBA team 6 isn't the Cowboys.
  std::vector<FavRef> favs = {{(uint8_t) League::NFL, 6}, {(uint8_t) League::NBA, 6}, {(uint8_t) League::NHL, 9}};
  LiveList live = {take_lg(League::NFL, 21, 13, "phi-lv"), take_lg(League::NBA, 2, 6, "bos-dal"),
                                take_lg(League::NHL, 9, 4, "dal-chi"), take_lg(League::NFL, 19, 6, "nyg-dal")};
  CHECK_EQ(live_fav_rank(live[0], favs), -1);
  CHECK_EQ(live_fav_rank(live[1], favs), 1);  // the Mavericks at home
  CHECK_EQ(live_fav_rank(live[2], favs), 2);  // the Stars away
  CHECK_EQ(live_fav_rank(live[3], favs), 0);
  // A game back after a restart: only the board's own side counts.
  CHECK_EQ(live_fav_side(live[1].league, live[1].home_id, favs), 1);
  CHECK_EQ(live_fav_side(live[1].league, live[1].away_id, favs), -1);
  CHECK_EQ(live_fav_side((uint8_t) League::MLB, 6, favs), -1);  // MLB 6 isn't a favorite
  CHECK_EQ(live_fav_side(live[1].league, 0, favs), -1);
  CHECK_EQ(live_fav_rank(take_lg(League::NBA, 19, 7, "x"), favs), -1);
  CHECK_EQ(live_fav_rank(take_lg(League::MLB, 6, 1, "x"), favs), -1);  // MLB 6 isn't a favorite

  // Stick: the favorite highest in the list, whatever is up now.
  CHECK_EQ(take_over_pick(live, favs, "", false, false), 3);
  CHECK_EQ(take_over_pick(live, favs, "bos-dal", false, false), 3);
  CHECK_EQ(take_over_pick(live, favs, "nyg-dal", false, false), 3);
  // Its game ended (the scan may still list it): the next favorite's.
  CHECK_EQ(take_over_pick(live, favs, "nyg-dal", true, false), 1);
  // No favorite on: the rotation picks.
  LiveList others = {live[0], take_lg(League::NBA, 19, 7, "x")};
  // One favorite's game among others: Alternate keeps it at every switch.
  LiveList lone = {live[0], live[1], others[1]};
  CHECK_EQ(live_fav_games(live, favs), 3);
  CHECK_EQ(live_fav_games(lone, favs), 1);
  CHECK_EQ(live_fav_games(others, favs), 0);
  CHECK_EQ(live_fav_games(live, {}), 0);
  CHECK_EQ(take_over_pick(lone, favs, "bos-dal", false, true), 1);
  CHECK_EQ(take_over_pick(others, favs, "", false, false), -1);
  CHECK_EQ(take_over_pick(others, {}, "", false, true), -1);
  CHECK_EQ(take_over_pick({}, favs, "", false, false), -1);

  // Alternate: the next favorite's game in list order, wrapping.
  CHECK_EQ(take_over_pick(live, favs, "", false, true), 3);         // not on one yet: the highest
  CHECK_EQ(take_over_pick(live, favs, "phi-lv", false, true), 3);   // on another game: the highest
  CHECK_EQ(take_over_pick(live, favs, "nyg-dal", false, true), 1);  // Cowboys, then Mavericks
  CHECK_EQ(take_over_pick(live, favs, "bos-dal", false, true), 2);  // then Stars
  CHECK_EQ(take_over_pick(live, favs, "dal-chi", false, true), 3);  // and back to the Cowboys
  // A kickoff scan (not the Switch every look) keeps the favorite that's up.
  CHECK_EQ(take_over_pick(live, favs, "nyg-dal", false, true, false), 3);
  CHECK_EQ(take_over_pick(live, favs, "bos-dal", false, true, false), 1);
  CHECK_EQ(take_over_pick(live, favs, "phi-lv", false, true, false), 3);  // on another game: the highest
  CHECK_EQ(take_over_pick(live, favs, "bos-dal", true, true, false), 3);  // it ended: the highest
  // A lone favorite's game stays up.
  LiveList one = {live[0], live[2]};
  CHECK_EQ(take_over_pick(one, favs, "dal-chi", false, true), 1);
  CHECK_EQ(take_over_pick(one, favs, "dal-chi", true, true), -1);  // and when it ends, nothing
  // Two favorites in one game count once.
  std::vector<FavRef> rivals = {{(uint8_t) League::NFL, 19}, {(uint8_t) League::NFL, 6}};
  LiveList derby = {live[0], live[3]};
  CHECK_EQ(take_over_pick(derby, rivals, "nyg-dal", false, true), 1);
  CHECK_EQ(live_fav_rank(live[3], rivals), 0);

  // The kickoff scan: at the kickoff, then every 2 minutes while ESPN still
  // says "pre", every 10 after 20 minutes late.
  const int64_t k = 1'800'000'000;
  CHECK_EQ(take_over_rescan_at(k - 3600, 0), (int64_t) 0);
  CHECK_EQ(take_over_rescan_at(k - 3600, k), k);
  CHECK_EQ(take_over_rescan_at(k, k), k + 120);
  CHECK_EQ(take_over_rescan_at(k + 19 * 60, k), k + 19 * 60 + 120);
  CHECK_EQ(take_over_rescan_at(k + 20 * 60, k), k + 20 * 60 + 600);
  // A scan with a league's read failed keeps the rescan already set when the
  // new one is none or later, and moves one already due two minutes out.
  const int64_t n = k - 3600;
  CHECK_EQ(take_over_rescan_keep(n, 0, k), k);              // the failed league held the kickoff
  CHECK_EQ(take_over_rescan_keep(n, k + 600, k), k);        // a later favorite doesn't push it back
  CHECK_EQ(take_over_rescan_keep(n, k - 600, k), k - 600);  // an earlier one comes first
  CHECK_EQ(take_over_rescan_keep(n, k, 0), k);              // nothing set before
  CHECK_EQ(take_over_rescan_keep(n, 0, 0), (int64_t) 0);
  CHECK_EQ(take_over_rescan_keep(k, 0, k), k + 120);  // this scan was the due one
  CHECK_EQ(take_over_rescan_keep(k, 0, 1), k + 120);  // a "scan now" after a settings change
  CHECK_EQ(take_over_rescan_keep(k, k + 60, k), k + 60);

  // The power goes during the Mavericks' game and is back a minute before the
  // Cowboys, higher in the list, kick off. With Stick, whatever Switch every
  // is, the board moves at their kickoff, as it would have with no power cut.
  // The board's own rules (start_job_, apply_job_), a poll every 10 s.
  for (uint32_t switch_min : {1u, 5u, 15u, 30u}) {
    const LiveList before = {live[1]}, after = {live[1], live[3]};
    std::string up = "bos-dal";
    const int fav = live_fav_side(live[1].league, live[1].home_id, favs);
    int64_t scan_at = take_over_rescan_back(fav, 0), moved = 0, looked = k - 60;
    int looks = 0;
    for (int64_t t = k - 60; t < k + 3600 && moved == 0; t += 10) {
      const bool due = scan_at != 0 && t >= scan_at;
      if (!due && !rotate_due((uint32_t) (t - looked) * 1000u, switch_min * 60000u, true, true, false, false, false))
        continue;
      looks++;
      looked = t;
      const LiveList &on = t < k ? before : after;
      const std::string &now_up = on[take_over_pick(on, favs, up, false, false, false)].event_id;
      if (now_up != up)
        moved = t;
      up = now_up;
      scan_at = take_over_rescan_at(t, t < k ? k : 0);
    }
    CHECK_EQ(up, std::string("nyg-dal"));
    CHECK_EQ(moved - k, (int64_t) 0);
    CHECK_EQ(looks, 2);  // one as it comes back, which stays, and one at the kickoff
  }
  // Back on a game of no favorite's: no scan, which could move it to another
  // game, and one a settings change asked for still comes.
  CHECK_EQ(take_over_rescan_back(-1, 0), (int64_t) 0);
  CHECK_EQ(take_over_rescan_back(-1, 1), (int64_t) 1);

  // Both at once, as the panel asks when that game is read: the Mavericks', a
  // game of nobody's, and either without Take over.
  LiveBack back = live_back(true, live[1].league, live[1].home_id, favs, {-1, 0});
  CHECK(back.live_fav == 1 && back.scan_at == 1);
  back = live_back(true, live[1].league, live[1].away_id, favs, {-1, k});
  CHECK(back.live_fav == -1 && back.scan_at == k);
  back = live_back(false, live[1].league, live[1].home_id, favs, {-1, 0});
  CHECK(back.live_fav == -1 && back.scan_at == 0);

  // The scan reports the earliest favorite kickoff it saw, per league's ids.
  std::string nfl = slurp("fixtures/scoreboard_nfl.json");
  LiveList games;
  int64_t next = 0, fav_next = -1;
  std::vector<uint32_t> cowboys = {6};
  CHECK(parse_live_games(nfl, games, &next, nullptr, nullptr, &cowboys, &fav_next));
  CHECK_EQ(fav_next, parse_iso8601_z("2026-09-14T00:20Z"));  // NYG @ DAL, Sunday night
  CHECK_EQ(next, parse_iso8601_z("2026-09-10T00:20Z"));      // the week's first game
  std::vector<uint32_t> two = {6, 25};
  CHECK(parse_live_games(nfl, games, &next, nullptr, nullptr, &two, &fav_next));
  CHECK_EQ(fav_next, parse_iso8601_z("2026-09-11T00:35Z"));  // the 49ers come first
  std::vector<uint32_t> nobody = {9999};
  CHECK(parse_live_games(nfl, games, &next, nullptr, nullptr, &nobody, &fav_next));
  CHECK_EQ(fav_next, (int64_t) 0);
}

static void test_fav_action() {
  // Football: the red zone at any score, the last two minutes of the 4th or
  // overtime only when it is a one-score game.
  GameSnapshot f = live_snap(Sport::FOOTBALL, 2, "8:00", 0, 28);
  CHECK(!in_action(f, League::NFL));
  f.is_red_zone = true;
  CHECK(in_action(f, League::NFL));
  f = live_snap(Sport::FOOTBALL, 4, "1:59", 21, 14);
  CHECK(in_action(f, League::NFL));
  CHECK(in_action(f, League::NCAA));
  f.display_clock = "2:01";
  CHECK(!in_action(f, League::NFL));
  f = live_snap(Sport::FOOTBALL, 2, "1:00", 21, 14);
  CHECK(!in_action(f, League::NFL));  // the end of the first half is not the action
  f = live_snap(Sport::FOOTBALL, 4, "1:00", 30, 14);
  CHECK(!in_action(f, League::NFL));  // two scores up
  f = live_snap(Sport::FOOTBALL, 5, "6:00", 17, 17);
  CHECK(!in_action(f, League::NFL));
  f.display_clock = "0:45";
  CHECK(in_action(f, League::NFL));
  f.short_detail = "End of 4th";
  CHECK(!in_action(f, League::NFL));  // a break in play
  f.short_detail = "0:45 - OT";
  f.state = GameState::POST;
  CHECK(!in_action(f, League::NFL));

  // Baseball: the bases loaded during a half inning, whatever the score.
  GameSnapshot b = live_snap(Sport::BASEBALL, 7, "", 1, 9);
  b.mlb.half = Half::TOP;
  b.mlb.bases = Baseball::FIRST | Baseball::THIRD;
  CHECK(!in_action(b, League::MLB));
  b.mlb.bases |= Baseball::SECOND;
  CHECK(in_action(b, League::MLB));
  b.mlb.half = Half::MID;
  CHECK(!in_action(b, League::MLB));

  // Basketball: the last two minutes of the last period (a college game has
  // two halves) or overtime, within six.
  GameSnapshot h = live_snap(Sport::BASKETBALL, 4, "1:30", 100, 95);
  CHECK(in_action(h, League::NBA));
  h.team_score = 110;
  CHECK(!in_action(h, League::NBA));
  h = live_snap(Sport::BASKETBALL, 2, "0:58", 70, 70);
  h.nba.regulation = 2;
  CHECK(in_action(h, League::MCBB));
  h.nba.regulation = 4;
  CHECK(!in_action(h, League::NBA));  // only the 2nd quarter
  GameSnapshot ot = hoops_event("fixtures/event_wnba_ot.json", kDream);
  CHECK(in_action(ot, League::WNBA));  // 20.8 left in overtime

  // Hockey: the last two minutes of the 3rd or overtime, within a goal.
  GameSnapshot k = live_snap(Sport::HOCKEY, 3, "1:10", 2, 3);
  CHECK(in_action(k, League::NHL));
  k.team_score = 1;
  CHECK(!in_action(k, League::NHL));
  k = live_snap(Sport::HOCKEY, 2, "1:10", 2, 3);
  CHECK(!in_action(k, League::NHL));

  // Soccer: from the 88th minute of the second half on, stoppage and extra
  // time included, within a goal.
  GameSnapshot s = soccer_event("fixtures/event_soccer_stoppage.json", kInter);
  CHECK(in_action(s, League::MLS));  // 2-1 at 90'+2'
  GameSnapshot m = live_snap(Sport::SOCCER, 2, "87'", 1, 1);
  CHECK(!in_action(m, League::EPL));
  m.display_clock = "88'";
  CHECK(in_action(m, League::EPL));
  m.display_clock = "105'";
  m.period = 3;
  CHECK(in_action(m, League::EPL));
  m = live_snap(Sport::SOCCER, 1, "45'+2'", 0, 0);
  CHECK(!in_action(m, League::EPL));

  // Jump to the action: the game at its action goes up in place of the
  // pick, stays up while the action lasts, then the board goes back.
  auto g = [](bool action) {
    FavGame x;
    x.valid = true;
    x.state = GameState::IN;
    x.action = action;
    return x;
  };
  std::vector<FavGame> games = {g(false), g(false), g(false)};
  CHECK_EQ(action_favorite(games, 0, 0), -1);
  games[2].action = true;
  CHECK_EQ(action_favorite(games, 0, 0), 2);
  games[1].action = true;
  CHECK_EQ(action_favorite(games, 0, 2), 2);  // already up for its action: stays
  CHECK_EQ(action_favorite(games, 0, 0), 1);  // else the first slot at its action
  games[0].action = true;
  CHECK_EQ(action_favorite(games, 0, 2), -1);  // the pick is at its action itself
  games = {g(false), g(false), g(false)};
  CHECK_EQ(action_favorite(games, 0, 2), -1);  // action over: back to the pick
  games[1].action = true;
  games[1].state = GameState::POST;
  CHECK_EQ(action_favorite(games, 0, 0), -1);  // a final is never the action
  CHECK_EQ(action_favorite({}, -1, -1), -1);

  // How long the moment counts: a minute from the last read that saw it, plus
  // the TV delay for the read that made the board jump.
  CHECK(!action_holds(0, 1000, 0, 0));
  CHECK(!action_holds(0, 30, 20, 90));  // never at its action, whatever the clock says
  CHECK(action_holds(1000, 1059, 1000, 0));
  CHECK(!action_holds(1000, 1060, 1000, 0));
  CHECK(action_holds(1000, 1119, 1000, 60));
  CHECK(!action_holds(1000, 1120, 1000, 60));
  CHECK(action_holds(1000, 1149, 1000, 90));
  CHECK(!action_holds(1000, 1150, 1000, 90));
  // A game the board didn't jump to keeps the plain minute.
  CHECK(action_holds(1000, 1059, 0, 90));
  CHECK(!action_holds(1000, 1060, 0, 90));
  // The first read after a jump skips the delay too, so it changes nothing.
  CHECK(action_holds(1002, 1121, 1000, 60));
  CHECK(!action_holds(1002, 1122, 1000, 60));
  // The plain minute is back once a read that waited has shown it, 70 s after the jump.
  CHECK(action_holds(1070, 1129, 1000, 60));
  CHECK(!action_holds(1070, 1130, 1000, 60));
  // A touchdown read 20 s after the jump is up 60 s later, at 80 s, with the
  // board still on that game.
  games = {g(false), g(false)};
  games[1].action = action_holds(1000, 1080, 1000, 60);
  CHECK_EQ(action_favorite(games, 0, 1), 1);
  games[1].action = action_holds(1070, 1080, 1000, 60);
  CHECK_EQ(action_favorite(games, 0, 1), 1);
  games[1].action = action_holds(1070, 1130, 1000, 60);
  CHECK_EQ(action_favorite(games, 0, 1), -1);

  // The banner when another favorite scores: the favorite's score first.
  GameSnapshot a = live_snap(Sport::FOOTBALL, 3, "8:00", 14, 17);
  GameSnapshot a2 = a;
  a2.team_score = 21;
  CHECK_EQ(fav_score_banner(a, a2), std::string("KC TD, 21-17"));
  a2.team_score = 20;
  CHECK_EQ(fav_score_banner(a, a2), std::string("KC TD, 20-17"));
  a2.team_score = 17;
  CHECK_EQ(fav_score_banner(a, a2), std::string("KC FG, 17-17"));
  a2.team_score = 15;
  CHECK_EQ(fav_score_banner(a, a2), std::string(""));  // a safety, or the extra point after a TD
  a2.team_score = 14;
  a2.opp_score = 24;
  CHECK_EQ(fav_score_banner(a, a2), std::string(""));  // only the favorite's own scores
  a2 = a;
  a2.team_score = 21;
  a2.state = GameState::POST;
  CHECK_EQ(fav_score_banner(a, a2), std::string(""));
  GameSnapshot pre = a;
  pre.state = GameState::PRE;
  CHECK_EQ(fav_score_banner(pre, a), std::string(""));  // the first poll since kickoff is the baseline
  a2 = a;
  a2.team_score = 21;
  a2.event_id = "2";
  CHECK_EQ(fav_score_banner(a, a2), std::string(""));

  GameSnapshot r = live_snap(Sport::BASEBALL, 5, "", 2, 2), r2 = r;
  r2.team_score = 3;
  CHECK_EQ(fav_score_banner(r, r2), std::string("KC RUN, 3-2"));
  r2.team_score = 5;
  CHECK_EQ(fav_score_banner(r, r2), std::string("KC 3 RUNS, 5-2"));
  r2.mlb.play_type = "Home Run";
  CHECK_EQ(fav_score_banner(r, r2), std::string("KC HR, 5-2"));
  GameSnapshot q = live_snap(Sport::SOCCER, 2, "60'", 0, 1), q2 = q;
  q2.team_score = 1;
  CHECK_EQ(fav_score_banner(q, q2), std::string("KC GOAL, 1-1"));
  q.sport = q2.sport = Sport::HOCKEY;
  CHECK_EQ(fav_score_banner(q, q2), std::string("KC GOAL, 1-1"));
  q.sport = q2.sport = Sport::BASKETBALL;
  CHECK_EQ(fav_score_banner(q, q2), std::string(""));
}

// Two favorites playing each other: one game with a card for each side. It
// keeps its sides on the board, and each score and the final come once.
static void test_rival_favorites() {
  const int64_t T = 1000000;
  FavRules r;
  r.release_s = 30;
  r.rotate_s = 60;
  auto card = [&](uint64_t event) {
    FavGame g = fav(GameState::IN, T);
    g.event = event;
    return g;
  };
  // DAL and PHI play each other (event 5001), HOU plays somebody else.
  const std::vector<FavGame> two = {card(5001), card(5001)};
  const std::vector<FavGame> three = {card(5001), card(5001), card(5002)};
  // The cards the board turns through, looked at once a second.
  auto turns = [&](const std::vector<FavGame> &games, int pinned, int secs) {
    std::string out;
    int at = -1;
    int64_t since = 0;
    for (int64_t t = T; t < T + secs; t++) {
      FavChoice c = pick_favorite(games, t, r, at, since, pinned);
      CHECK(c.locked);
      if (c.index == at)
        continue;
      at = c.index;
      since = t;
      out += std::to_string(at);
    }
    return out;
  };
  r.alternate = true;
  CHECK_EQ(turns(two, -1, 600), std::string("0"));      // DAL's side for all ten minutes
  CHECK_EQ(turns(three, -1, 240), std::string("0202"));  // the game and HOU's, a minute each
  CHECK_EQ(turns(two, 1, 600), std::string("1"));       // PHI's remote button: its side
  CHECK_EQ(turns(three, 1, 600), std::string("1"));
  r.alternate = false;
  CHECK_EQ(turns(three, -1, 600), std::string("0"));
  // A playlist with PHI in it and not DAL shows PHI's side, with or without
  // Only this list's games.
  std::vector<FavGame> list = two;
  list[0].in_list = false;
  CHECK_EQ(turns(list, -1, 600), std::string("1"));
  r.alternate = true;
  CHECK_EQ(turns(list, -1, 600), std::string("1"));
  r.only_list = true;
  CHECK_EQ(turns(list, -1, 600), std::string("1"));
  r.only_list = false;
  // Jump to the action puts up the same side its turn does.
  std::vector<FavGame> act = {card(5001), card(5001), card(5002)};
  act[0].action = act[1].action = true;
  CHECK_EQ(action_favorite(act, 2, 2), 0);
  act[0].in_list = false;
  CHECK_EQ(action_favorite(act, 2, 2), 1);
  act[1].in_list = false;
  CHECK_EQ(action_favorite(act, 2, 2), 0);
  // Two cards with no game id are never taken for one game, nor are two games.
  CHECK_EQ(turns({card(0), card(0)}, -1, 120), std::string("01"));
  CHECK_EQ(turns({card(5001), card(5002)}, -1, 120), std::string("01"));
  // One side has no card yet: the other's has the board till it does.
  std::vector<FavGame> late = two;
  late[0].valid = false;
  CHECK_EQ(turns(late, -1, 120), std::string("1"));

  // A read for DAL, at home: PHI 14, DAL 7 at the end. PHI's card, left at
  // 0-0 in the first quarter, stands where the game does, so putting it up
  // celebrates nothing again.
  GameSnapshot phi = live_snap(Sport::FOOTBALL, 1, "15:00", 0, 0);
  GameSnapshot dal = live_snap(Sport::FOOTBALL, 4, "2:00", 7, 14);
  read_other_side(dal, phi);
  CHECK_EQ(phi.team_score, 14);
  CHECK_EQ(phi.opp_score, 7);
  CHECK_EQ(phi.period, 4);
  CHECK_EQ(phi.display_clock, std::string("2:00"));
  GameSnapshot phi_read = live_snap(Sport::FOOTBALL, 4, "1:50", 14, 7);  // PHI's own next read
  CHECK_EQ(decide_splash(phi, phi_read, true).text, std::string(""));
  dal.state = GameState::POST;
  dal.completed = true;
  dal.short_detail = "Final";
  read_other_side(dal, phi);
  CHECK(phi.state == GameState::POST);
  CHECK(phi.completed);
  CHECK_EQ(phi.short_detail, std::string("Final"));
  phi_read.state = GameState::POST;
  phi_read.completed = true;
  CHECK_EQ(decide_splash(phi, phi_read, true).text, std::string(""));  // PHI WINS! played already
  // The final leaves the board once, 30 seconds on, for both.
  std::vector<FavGame> over = two;
  for (auto &g : over) {
    g.state = GameState::POST;
    g.final_epoch = T;
  }
  CHECK_EQ(pick_favorite(over, T + 29, r, 0, T, -1).index, 0);
  CHECK(pick_favorite(over, T + 29, r, 0, T, -1).locked);
  CHECK(!pick_favorite(over, T + 30, r, 0, T, -1).locked);
  // A shootout's goals change sides too.
  GameSnapshot won = live_snap(Sport::SOCCER, 5, "120'", 1, 1), lost = won;
  won.soc.team_shootout = 4;
  won.soc.opp_shootout = 3;
  read_other_side(won, lost);
  CHECK_EQ(lost.soc.team_shootout, 3);
  CHECK_EQ(lost.soc.opp_shootout, 4);

  // HOU has the board. The one read of the rivals' game gives the banner for
  // whichever of them scored.
  GameSnapshot was = live_snap(Sport::FOOTBALL, 2, "9:00", 7, 0), now = was;
  was.opp_abbr = now.opp_abbr = "PHI";
  now.opp_score = 7;
  CHECK_EQ(fav_score_banner(was, now), std::string(""));  // PHI is nobody's favorite
  CHECK_EQ(fav_score_banner(was, now, true), std::string("PHI TD, 7-7"));
  now.opp_score = 1;
  CHECK_EQ(fav_score_banner(was, now, true), std::string(""));
  now.opp_score = 0;
  now.team_score = 10;
  CHECK_EQ(fav_score_banner(was, now, true), std::string("KC FG, 10-0"));

  // Home Assistant: either side's score is the owner's team's, once.
  HaTracker t;
  HaContext c = ha_ctx();
  c.both_ours = true;
  CHECK(t.update(live(0, 0), c).empty());
  auto e = t.update(live(0, 7), c);
  CHECK_EQ(kinds(e), std::string("score,lead_change"));
  CHECK_EQ(e[0].team, std::string("PHI"));
  CHECK(e[0].my_team);
  e = t.update(live(7, 7), c);
  CHECK_EQ(e[0].team, std::string("DAL"));
  CHECK(e[0].my_team);
  CHECK(t.update(live(7, 7), c).empty());
}

// The boot preview's logo URL (team_logo_url) is the one ESPN's own game
// document names, for both sides, so the logo cache downloads each logo once.
// The single-event documents carry the scoreboard's event object as is.
static void test_logo_url_matches_game() {
  struct Case {
    League league;
    Sport sport;
    const char *file;
    uint32_t team;
  };
  const Case cases[] = {
      {League::MLB, Sport::BASEBALL, "fixtures/event_mlb_final.json", kWhiteSox},
      {League::MLB, Sport::BASEBALL, "fixtures/event_mlb_pre.json", kBrewers},
      {League::NBA, Sport::BASKETBALL, "fixtures/event_nba_final.json", kPacers},
      {League::WNBA, Sport::BASKETBALL, "fixtures/event_wnba_final.json", kDream},
      {League::MCBB, Sport::BASKETBALL, "fixtures/event_mcbb_final.json", kUConn},
      {League::EPL, Sport::SOCCER, "fixtures/event_epl_final.json", kArsenal},
      {League::MLS, Sport::SOCCER, "fixtures/event_mls_final.json", kMiami},
#if LEAGUE_NWSL()
      {League::NWSL, Sport::SOCCER, "fixtures/event_nwsl_final.json", 20907},
#endif
#if LEAGUE_GLEAGUE()
      {League::GLEAGUE, Sport::BASKETBALL, "fixtures/event_gleague_ot_final.json", 128019},
      {League::GLEAGUE, Sport::BASKETBALL, "fixtures/event_gleague_finals.json", 9},
      {League::GLEAGUE, Sport::BASKETBALL, "fixtures/event_gleague_pre.json", 7},
#endif
#if LEAGUE_CBASE()
      {League::CBASE, Sport::BASEBALL, "fixtures/event_cbase_final.json", 96},  // UNC
#endif
#if LEAGUE_CSOFT()
      {League::CSOFT, Sport::BASEBALL, "fixtures/event_csoft_final.json", 538},  // TEX
#endif
  };
  for (const auto &c : cases) {
    GameSnapshot s;
    std::string json = slurp(c.file);
    CHECK(parse_event_str(json, c.sport, c.team, s, root_id(json)));
    CHECK(!s.team_logo.empty() && !s.opp_logo.empty());
    CHECK_EQ(team_logo_url(c.league, s.team_id, s.team_abbr.c_str()), s.team_logo);
    CHECK_EQ(team_logo_url(c.league, s.opp_id, s.opp_abbr.c_str()), s.opp_logo);
  }
}

// Each game's leaders are read once a stage, however many finals take turns
// on the board (they used to share one place, and each turn read again).
static void test_leaders_book() {
  std::unique_ptr<LeadersBook> b(new LeadersBook);
  auto read = [](const std::string &id, LeadersStage st, const char *name) {
    GameLeaders l;
    l.valid = true;
    l.event_id = id;
    l.stage = st;
    if (name != nullptr)
      l.team.add(name, "40 pts");
    return l;
  };
  // Ten-second turns between finals, for two hours, served
  // or refused: the reads for each.
  auto evening = [&](int finals, bool served) {
    *b = LeadersBook{};
    std::vector<int> reads(finals, 0);
    uint32_t now = 0xFFFFFFFFu - 60 * 1000;  // millis() wraps on the way
    for (int turn = 0; turn < 720; turn++, now += 10000) {
      const int i = turn % finals;
      const std::string id = std::to_string(401910051 + i);
      if (!b->due(id, LeadersStage::FINAL, now))
        continue;
      b->start(id, LeadersStage::FINAL, 2, now);
      reads[i]++;
      if (served)
        b->done(read(id, LeadersStage::FINAL, "Tatum"));
    }
    return reads;
  };
  for (int finals : {1, 2, 3, (int) kLeadersGames}) {
    for (int n : evening(finals, true))
      CHECK_EQ(n, 1);
    for (int i = 0; i < finals; i++)
      CHECK(b->read_at(std::to_string(401910051 + i), LeadersStage::FINAL) != nullptr);
    for (int n : evening(finals, false))
      CHECK_EQ(n, 3);
    CHECK(b->read_at("401910051", LeadersStage::FINAL) == nullptr);
  }

  // One game from halftime to its final, with another game's in between
  *b = LeadersBook{};
  CHECK(b->due("1", LeadersStage::HALF, 1000));
  b->start("1", LeadersStage::HALF, 2, 1000);
  CHECK(!b->due("1", LeadersStage::HALF, 1000 + kLeadersRetryMs - 1));  // under way, or failed a moment ago
  CHECK(b->due("1", LeadersStage::HALF, 1000 + kLeadersRetryMs));
  b->done(read("1", LeadersStage::HALF, "Tatum"));
  CHECK(!b->due("1", LeadersStage::HALF, 1000 + kLeadersRetryMs));
  b->find("1")->half_shown = true;
  b->start("2", LeadersStage::FINAL, 2, 2000);
  b->done(read("2", LeadersStage::FINAL, "George"));
  CHECK(b->find("1")->half_shown);  // the other game's read doesn't bring its card back
  CHECK_EQ(b->read_at("1", LeadersStage::HALF)->team.lines[0].name, std::string("Tatum"));
  CHECK_EQ(b->read_at("2", LeadersStage::FINAL)->team.lines[0].name, std::string("George"));
  CHECK(b->read_at("1", LeadersStage::FINAL) == nullptr);
  CHECK(b->due("1", LeadersStage::FINAL, 2001));  // the final reads again, with its own tries
  b->start("1", LeadersStage::FINAL, 2, 2001);
  CHECK(b->read_at("1", LeadersStage::HALF) == nullptr);
  CHECK_EQ((int) b->find("1")->tries, 1);
  // A read that answers for a stage the game has left is dropped
  b->done(read("1", LeadersStage::HALF, "Tatum"));
  CHECK(!b->find("1")->leaders.valid);
  // A summary with no leaders in it counts as read
  b->done(read("1", LeadersStage::FINAL, nullptr));
  CHECK(!b->due("1", LeadersStage::FINAL, 2001 + kLeadersRetryMs));

  // A seventeenth game takes the place of the one tried longest ago
  *b = LeadersBook{};
  for (int i = 0; i < (int) kLeadersGames; i++) {
    b->start(std::to_string(100 + i), LeadersStage::FINAL, 2, i);
    b->done(read(std::to_string(100 + i), LeadersStage::FINAL, "Tatum"));
  }
  b->start("200", LeadersStage::FINAL, 2, 50);
  CHECK(b->find("100") == nullptr);
  CHECK(b->read_at("101", LeadersStage::FINAL) != nullptr);
  CHECK(b->find("200") != nullptr);
  CHECK(b->find("") == nullptr);  // no game on the board isn't a free place

  // Two favorites that played each other: the final is on the board from
  // either side, another final between them. One read, and each side's lines
  // stay with their team.
  *b = LeadersBook{};
  b->start("1", LeadersStage::FINAL, 8, 0);  // read for DET
  GameLeaders both = read("1", LeadersStage::FINAL, "Cunningham");
  both.opp.add("Ball", "31 pts");
  b->done(both);
  b->start("2", LeadersStage::FINAL, 22, 1000);
  b->done(read("2", LeadersStage::FINAL, "Simons"));
  CHECK(!b->due("1", LeadersStage::FINAL, 500000));
  for (int width : {64, 128}) {
    LeadersCardText det = leaders_card_text(*b->read_at("1", LeadersStage::FINAL), width, 55, b->other_side("1", 8));
    LeadersCardText cha = leaders_card_text(*b->read_at("1", LeadersStage::FINAL), width, 55, b->other_side("1", 30));
    CHECK_EQ(det.team_body, width == 64 ? std::string("Cunni 40 pts") : std::string("Cunningham 40 pts"));
    CHECK_EQ(det.opp_body, std::string("Ball 31 pts"));
    CHECK_EQ(cha.team_body, det.opp_body);
    CHECK_EQ(cha.opp_body, det.team_body);
  }
}

// This game's leaders at halftime and the final (game_leaders.h), from the
// recorded summary documents: each sport, a game with no leaders yet, a
// document cut short, and the card at both widths.
static void test_game_leaders() {
  // When the read happens: football and basketball halftime, hockey's second
  // intermission, baseball after the 5th, and a completed final. Never soccer.
  GameSnapshot h = hoops_event("fixtures/event_wnba_half.json", kLiberty);
  CHECK(leaders_stage(h) == LeadersStage::HALF);
  GameSnapshot live = nhl_event("fixtures/event_nhl_live.json", kAvalanche);
  CHECK(leaders_stage(live) == LeadersStage::NONE);
  GameSnapshot end = nhl_event("fixtures/event_nhl_end.json", kPenguins);
  CHECK(leaders_stage(end) == (end.period == 2 ? LeadersStage::HALF : LeadersStage::NONE));
  GameSnapshot end2 = end;
  end2.period = 2;
  end2.short_detail = "End of 2nd";
  CHECK(leaders_stage(end2) == LeadersStage::HALF);
  end2.period = 1;
  CHECK(leaders_stage(end2) == LeadersStage::NONE);
  GameSnapshot fifth = mlb_event("fixtures/event_mlb_end.json", kBraves);  // End 5th
  CHECK_EQ(fifth.period, 5);
  CHECK(leaders_stage(fifth) == LeadersStage::HALF);
  GameSnapshot top = mlb_event("fixtures/event_mlb_top.json", kBraves);  // Top 7th
  CHECK(leaders_stage(top) == LeadersStage::NONE);
  GameSnapshot fin = nhl_event("fixtures/event_nhl_final.json", kCapitals);
  CHECK(leaders_stage(fin) == LeadersStage::FINAL);
  GameSnapshot soc;
  CHECK(parse_event_str(slurp("fixtures/event_soccer_halftime.json"), Sport::SOCCER, kVasco, soc));
  CHECK(leaders_stage(soc) == LeadersStage::NONE);
  GameSnapshot pre;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_pre_dal.json"), Sport::FOOTBALL, 6, pre, "401873007"));
  CHECK(leaders_stage(pre) == LeadersStage::NONE);
  CHECK_EQ(std::string(leaders_stage_name(LeadersStage::HALF)), std::string("halftime"));

  CHECK_EQ(summary_url(League::NFL, "401873009"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/football/nfl/summary?event=401873009"));
  CHECK_EQ(summary_url(League::MLB, "401908045"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/baseball/mlb/summary?event=401908045"));

  // NFL final, DAL 24 at PHI, read as Dallas: passing, rushing, receiving
  GameLeaders l;
  CHECK(parse_summary_str(slurp("fixtures/summary_nfl_final.json"), Sport::FOOTBALL, 6, "401873009",
                          LeadersStage::FINAL, l));
  CHECK(l.valid && l.any());
  CHECK_EQ(l.event_id, std::string("401873009"));
  CHECK(l.stage == LeadersStage::FINAL);
  CHECK_EQ((int) l.team.count, 3);
  CHECK_EQ(l.team.lines[0].name, std::string("Prescott"));
  CHECK_EQ(l.team.lines[0].stat, std::string("212 yds 3 TD"));
  CHECK_EQ(l.team.lines[1].name, std::string("Williams"));
  CHECK_EQ(l.team.lines[1].stat, std::string("155 yds 1 TD"));
  CHECK_EQ(l.team.lines[2].name, std::string("Lamb"));
  CHECK_EQ(l.team.lines[2].stat, std::string("74 yds 2 TD"));
  CHECK_EQ((int) l.opp.count, 3);
  CHECK_EQ(l.opp.lines[0].name, std::string("McKee"));
  CHECK_EQ(l.opp.lines[0].stat, std::string("211 yds 1 TD"));
  CHECK_EQ(l.opp.lines[1].stat, std::string("62 yds 1 TD"));
  // Read as Philadelphia the sides swap
  GameLeaders phi;
  CHECK(parse_summary_str(slurp("fixtures/summary_nfl_final.json"), Sport::FOOTBALL, 21, "401873009",
                          LeadersStage::FINAL, phi));
  CHECK_EQ(phi.team.lines[0].name, std::string("McKee"));
  CHECK_EQ(phi.opp.lines[0].name, std::string("Prescott"));
  // Some other game's document is refused
  CHECK(!parse_summary_str(slurp("fixtures/summary_nfl_final.json"), Sport::FOOTBALL, 6, "401873010",
                           LeadersStage::FINAL, phi));

  // College football has the same leaders
  GameLeaders cfb;
  CHECK(parse_summary_str(slurp("fixtures/summary_ncaa_final.json"), Sport::FOOTBALL, 2390, "401858274",
                          LeadersStage::FINAL, cfb));
  CHECK_EQ(cfb.team.lines[0].name, std::string("Mensah"));
  CHECK_EQ(cfb.team.lines[0].stat, std::string("387 yds 4 TD"));
  CHECK_EQ(cfb.team.lines[2].name, std::string("Toney"));
  CHECK_EQ(cfb.team.lines[2].stat, std::string("194 yds 3 TD"));

  // NBA final, BKN at BOS, read as Boston: points and rebounds
  GameLeaders nba;
  CHECK(parse_summary_str(slurp("fixtures/summary_nba_final.json"), Sport::BASKETBALL, 2, "401909877",
                          LeadersStage::FINAL, nba));
  CHECK_EQ((int) nba.team.count, 2);
  CHECK_EQ(nba.team.lines[0].name, std::string("Tatum"));
  CHECK_EQ(nba.team.lines[0].stat, std::string("40 pts"));
  CHECK_EQ(nba.team.lines[1].name, std::string("George"));
  CHECK_EQ(nba.team.lines[1].stat, std::string("7 reb"));
  CHECK_EQ(nba.opp.lines[0].name, std::string("Porter Jr."));
  CHECK_EQ(nba.opp.lines[0].stat, std::string("27 pts"));
  CHECK_EQ(nba.opp.lines[1].stat, std::string("12 reb"));

  // At halftime the leaders are the half's
  GameLeaders half;
  CHECK(parse_summary_str(slurp("fixtures/summary_nba_half.json"), Sport::BASKETBALL, 15, "401909887",
                          LeadersStage::HALF, half));
  CHECK(half.stage == LeadersStage::HALF);
  CHECK_EQ(half.team.lines[0].name, std::string("Herro"));
  CHECK_EQ(half.team.lines[0].stat, std::string("14 pts"));
  CHECK_EQ(half.opp.lines[0].name, std::string("Thompson"));
  CHECK_EQ(half.opp.lines[1].name, std::string("Eason"));
  CHECK_EQ(half.opp.lines[1].stat, std::string("8 reb"));

  // No leaders in the document: valid, nothing to show, no retry needed
  GameLeaders none;
  CHECK(parse_summary_str(slurp("fixtures/summary_nba_no_leaders.json"), Sport::BASKETBALL, 3, "401909889",
                          LeadersStage::HALF, none));
  CHECK(none.valid);
  CHECK(!none.any());
  CHECK_EQ((int) leaders_card_text(none, 128).font, 0);

  // NHL final, CBJ at PHI, read as Columbus: goals and assists
  GameLeaders nhl;
  CHECK(parse_summary_str(slurp("fixtures/summary_nhl_final.json"), Sport::HOCKEY, 29, "401892585",
                          LeadersStage::FINAL, nhl));
  CHECK_EQ((int) nhl.team.count, 2);
  CHECK_EQ(nhl.team.lines[0].name, std::string("Johnson"));
  CHECK_EQ(nhl.team.lines[0].stat, std::string("2 goals"));
  CHECK_EQ(nhl.team.lines[1].name, std::string("Werenski"));
  CHECK_EQ(nhl.team.lines[1].stat, std::string("2 assists"));
  CHECK_EQ(nhl.opp.lines[0].name, std::string("Zegras"));
  CHECK_EQ(nhl.opp.lines[0].stat, std::string("1 goal"));
  CHECK_EQ(nhl.opp.lines[1].stat, std::string("1 assist"));
  // The second intermission
  GameLeaders end2l;
  CHECK(parse_summary_str(slurp("fixtures/summary_nhl_end2.json"), Sport::HOCKEY, 23, "401892596",
                          LeadersStage::HALF, end2l));
  CHECK_EQ(end2l.team.lines[0].name, std::string("Tuch"));
  CHECK_EQ(end2l.team.lines[1].name, std::string("Strome"));
  CHECK_EQ(end2l.team.lines[1].stat, std::string("2 assists"));

  // MLB final, MIL at TB in 12, read as Tampa Bay: the starter's line, then
  // the top hitter, from the box score (the summary has no leaders)
  GameLeaders mlb;
  CHECK(parse_summary_str(slurp("fixtures/summary_mlb_final.json"), Sport::BASEBALL, 30, "401908045",
                          LeadersStage::FINAL, mlb));
  CHECK_EQ((int) mlb.team.count, 2);
  CHECK_EQ(mlb.team.lines[0].name, std::string("Jax"));
  CHECK_EQ(mlb.team.lines[0].stat, std::string("4.0 IP 2 ER 6 K"));
  CHECK_EQ(mlb.opp.lines[0].name, std::string("May"));
  CHECK_EQ(mlb.opp.lines[0].stat, std::string("3.0 IP 2 ER 3 K"));
  CHECK(!mlb.team.lines[1].name.empty());
  CHECK(mlb.team.lines[1].stat.find('-') != std::string::npos);
  CHECK(!mlb.opp.lines[1].name.empty());

  // A document cut short, at every tenth of its length, is a failed read,
  // never a crash or a half-filled card
  {
    std::string json = slurp("fixtures/summary_nba_final.json");
    for (int i = 1; i < 10; i++) {
      GameLeaders cut;
      CHECK(!parse_summary_str(json.substr(0, json.size() * i / 10), Sport::BASKETBALL, 2, "401909877",
                               LeadersStage::FINAL, cut));
      CHECK(!cut.valid);
    }
    GameLeaders bad;
    CHECK(!parse_summary_str("not json", Sport::BASKETBALL, 2, "401909877", LeadersStage::FINAL, bad));
    CHECK(!parse_summary_str("{}", Sport::BASKETBALL, 2, "401909877", LeadersStage::FINAL, bad));
  }

  // The fixture keeps only what the panel reads, but ESPN's summary carries
  // hundreds of KB it doesn't: the play-by-play, drives, odds. Put a large
  // block like that back, at the top and inside the box score, with nested
  // lists, escaped quotes, braces in strings and a "leaders" key of its own,
  // and the filter skips it: the same leaders as the plain file
  {
    std::string play =
        "{\"id\":\"4019098770001\",\"type\":{\"id\":\"92\",\"text\":\"Jump Ball\"},"
        "\"text\":\"Tatum vs. \\\"Porter\\\" {jump} [tip]\",\"period\":{\"number\":1},"
        "\"participants\":[{\"athlete\":{\"id\":\"4065648\"}},[[1,2],[3]]],"
        "\"leaders\":[{\"name\":\"points\",\"leaders\":[{\"displayValue\":\"99 pts\"}]}],"
        "\"coordinate\":{\"x\":-214748340,\"y\":1.5e3},\"scoringPlay\":false,\"note\":null}";
    std::string plays = "\"plays\":[";
    for (int i = 0; i < 1000; i++) plays += (i ? "," : "") + play;
    plays += "],";
    std::string json = slurp("fixtures/summary_nba_final.json");
    const std::string box = "{\"boxscore\":{";
    CHECK(json.compare(0, box.size(), box) == 0);
    json = "{" + plays + "\"drives\":{\"previous\":[" + play + "]},\"boxscore\":{" + plays + json.substr(box.size());
    CHECK(json.size() > 600000);
    GameLeaders big;
    CHECK(parse_summary_str(json, Sport::BASKETBALL, 2, "401909877", LeadersStage::FINAL, big));
    CHECK_EQ((int) big.team.count, 2);
    CHECK_EQ(big.team.lines[0].name, std::string("Tatum"));
    CHECK_EQ(big.team.lines[0].stat, std::string("40 pts"));
    CHECK_EQ(big.team.lines[1].stat, std::string("7 reb"));
    CHECK_EQ(big.opp.lines[0].name, std::string("Porter Jr."));
    CHECK_EQ(big.opp.lines[0].stat, std::string("27 pts"));
  }

  // The stat text on its own
  CHECK_EQ(espn::detail::football_game_stat("23/35, 211 YDS, 1 TD, 1 INT"), std::string("211 yds 1 TD"));
  CHECK_EQ(espn::detail::football_game_stat("7 CAR, 62 YDS"), std::string("62 yds"));
  CHECK_EQ(espn::detail::football_game_stat("7 CAR, 62 YDS, 0 TD"), std::string("62 yds"));
  CHECK_EQ(espn::detail::football_game_stat("5 REC"), std::string(""));
  CHECK_EQ(espn::detail::count_stat("1", "goal", "goals"), std::string("1 goal"));
  CHECK_EQ(espn::detail::count_stat("0", "goal", "goals"), std::string(""));
  CHECK_EQ(espn::detail::count_stat("35.5", "pt", "pts"), std::string(""));
  CHECK_EQ(espn::detail::count_stat("", "pt", "pts"), std::string(""));
  CHECK_EQ(espn::detail::pitching_stat({"IP", "H", "R", "ER", "BB", "K"}, {"7.0", "3", "1", "1", "2", "9"}),
           std::string("7.0 IP 1 ER 9 K"));
  CHECK_EQ(espn::detail::pitching_stat({"H", "R"}, {"3", "1"}), std::string(""));
  CHECK_EQ(espn::detail::batting_stat({"H-AB", "AB", "R", "H", "RBI", "HR"}, {"2-4", "4", "1", "2", "3", "1"}),
           std::string("2-4 1 HR"));
  CHECK_EQ(espn::detail::batting_stat({"H-AB", "AB", "R", "H", "RBI", "HR"}, {"2-4", "4", "1", "2", "3", "0"}),
           std::string("2-4 3 RBI"));
  CHECK_EQ(espn::detail::batting_stat({"H-AB", "AB", "R", "H", "RBI", "HR"}, {"0-4", "4", "0", "0", "0", "0"}),
           std::string(""));
  CHECK_EQ(espn::detail::fit_leader({"Alexander-Walker", "23 pts"}, 17), std::string("Alexander- 23 pts"));
  CHECK_EQ(espn::detail::fit_leader({"Tatum", "40 pts"}, 17), std::string("Tatum 40 pts"));
  CHECK_EQ(espn::detail::fit_leader({"Antetokounmpo", "12 reb"}, 8), std::string("Ant 12 reb"));
  // A stat too long for its room loses whole pairs from its end, never part
  // of a number, and keeps its first
  CHECK_EQ(espn::detail::fit_leader({"Prescott", "212 yds 3 TD"}, 12), std::string("Pres 212 yds"));
  CHECK_EQ(espn::detail::fit_leader({"Jax", "4.0 IP 2 ER 6 K"}, 12), std::string("Jax 4.0 IP"));
  CHECK_EQ(espn::detail::fit_leader({"Rasmussen", "4.0 IP 1 ER 4 K"}, 17), std::string("Rasmu 4.0 IP 1 ER"));
  CHECK_EQ(espn::detail::fit_leader({"Simpson", "2-4 1 HR"}, 9), std::string("Simps 2-4"));
  // Names are folded to what the fonts draw and cut by character, never
  // through the middle of one.
  CHECK_EQ(espn::detail::leader_surname("L. Dončić"), std::string("Doncic"));
  CHECK_EQ(espn::detail::leader_surname("J. Šlafkovský"), std::string("Slafkovský"));
  CHECK_EQ(espn::detail::fit_leader({"Peña", "2-4 1 HR"}, 13), std::string("Peña 2-4 1 HR"));
  CHECK_EQ(espn::detail::fit_leader({"Peña", "2-4 1 HR"}, 12), std::string("Peñ 2-4 1 HR"));
  CHECK_EQ(espn::detail::glyph_prefix("Peña", 3), std::string("Peñ"));
  CHECK_EQ(espn::detail::glyph_count("Peña"), (size_t) 4);
  CHECK(espn::detail::leader_fits({"Rasmussen", "4.0 IP 1 ER 4 K"}, 21));
  CHECK(!espn::detail::leader_fits({"Rasmussen", "4.0 IP 1 ER 4 K"}, 17));

  // The card: football's three lines a side take the small font at 128 wide
  LeadersCardText c = leaders_card_text(l, 128);
  CHECK_EQ((int) c.font, 8);
  CHECK(c.logos);
  CHECK_EQ((int) c.text_x, 22);
  CHECK_EQ((int) c.pitch, 9);
  CHECK_EQ((int) c.block_h, 27);
  CHECK_EQ(c.team_body, std::string("Prescott 212 yds 3 TD\nWilliams 155 yds 1 TD\nLamb 74 yds 2 TD"));
  CHECK_EQ(c.opp_body, std::string("McKee 211 yds 1 TD\nBarkley 62 yds 1 TD\nLemon 67 yds 1 TD"));
  // Two lines a side read in the big font
  c = leaders_card_text(nba, 128);
  CHECK_EQ((int) c.font, 12);
  CHECK_EQ((int) c.pitch, 13);
  CHECK_EQ((int) c.block_h, 26);
  CHECK_EQ(c.team_body, std::string("Tatum 40 pts\nGeorge 7 reb"));
  CHECK_EQ(c.opp_body, std::string("Porter Jr. 27 pts\nPorter Jr. 12 reb"));
  // Baseball's pitching line doesn't fit the big font whole, so it takes the
  // small one, with the line whole
  c = leaders_card_text(mlb, 128);
  CHECK_EQ((int) c.font, 8);
  CHECK_EQ((int) c.pitch, 13);
  CHECK_EQ((int) c.block_h, 26);
  CHECK_EQ(c.team_body.substr(0, c.team_body.find('\n')), std::string("Jax 4.0 IP 2 ER 6 K"));
  // One line a side still leaves room for the logo and the abbreviation
  GameLeaders single = nba;
  single.team.count = 1;
  single.opp.count = 1;
  c = leaders_card_text(single, 128);
  CHECK_EQ((int) c.font, 12);
  CHECK_EQ((int) c.block_h, 26);
  // A 64 wide panel: one line a side, in the small font
  c = leaders_card_text(l, 64);
  CHECK_EQ((int) c.font, 8);
  CHECK(!c.logos);
  CHECK_EQ((int) c.block_h, 18);
  CHECK_EQ(c.team_body, std::string("Pres 212 yds"));
  c = leaders_card_text(nba, 64);
  CHECK_EQ(c.team_body, std::string("Tatum 40 pts"));
  CHECK_EQ(c.opp_body, std::string("Porte 27 pts"));
  c = leaders_card_text(mlb, 64);
  CHECK_EQ(c.team_body, std::string("Jax 4.0 IP"));
  // No line is wider than its room, at either width, for any sport
  for (const GameLeaders *g : {&l, &nba, &mlb}) {
    for (int w : {64, 128}) {
      LeadersCardText t = leaders_card_text(*g, w);
      const size_t room = (size_t) (w - t.text_x) / (t.font == 12 ? 6 : 5);
      for (const std::string &body : {t.team_body, t.opp_body}) {
        size_t start = 0;
        while (start <= body.size()) {
          size_t end = body.find('\n', start);
          std::string line = body.substr(start, end == std::string::npos ? std::string::npos : end - start);
          CHECK(line.size() <= room);
          if (end == std::string::npos)
            break;
          start = end + 1;
        }
      }
    }
  }
  // A side with nothing leaves its block empty
  GameLeaders one = nba;
  one.opp = LeaderSide{};
  c = leaders_card_text(one, 128);
  CHECK_EQ((int) c.font, 12);
  CHECK(c.opp_body.empty());
  CHECK_EQ((int) leaders_card_text(GameLeaders{}, 128).font, 0);
}

// Tournament rows (tourney.h): when each is offered, which games count, the
// title game and the round on a card. Expected values are the calendar's and
// the recorded ESPN days' (fixtures day_*_2025*, day_*_2026*), read by hand.
void test_tourney() {
  // Windows, both ends in; Bowl season runs over New Year.
  CHECK(!tourney_window(1, 12, 9));
  CHECK(tourney_window(1, 12, 10));
  CHECK(tourney_window(1, 12, 31));
  CHECK(tourney_window(1, 1, 1));
  CHECK(tourney_window(1, 1, 31));
  CHECK(!tourney_window(1, 2, 1));
  CHECK(!tourney_window(1, 7, 4));
  CHECK(!tourney_window(2, 1, 7));
  CHECK(tourney_window(2, 1, 8));
  CHECK(tourney_window(2, 2, 20));
  CHECK(!tourney_window(2, 2, 21));
  CHECK(!tourney_window(3, 11, 30));
  CHECK(tourney_window(3, 12, 1));
  CHECK(tourney_window(3, 12, 31));
  CHECK(!tourney_window(3, 1, 1));
  CHECK(!tourney_window(0, 12, 20));
  CHECK(!tourney_window(4, 12, 20));
  CHECK(!tourney_window(1, 0, 20));
  CHECK(!tourney_window(1, 13, 1));
  CHECK(!tourney_window(1, 12, 0));
  CHECK(!tourney_window(1, 12, 32));
  CHECK_EQ((int) tourney_by_key("bowls"), 1);
  CHECK_EQ((int) tourney_by_key("nfl_playoffs"), 2);
  CHECK_EQ((int) tourney_by_key("ncaa_volleyball"), 3);
  CHECK_EQ((int) tourney_by_key("march_madness"), 0);
  CHECK_EQ((int) tourney_by_key(""), 0);
  CHECK(tourney_info(0) == nullptr);
  CHECK(tourney_info(kTourneyCount + 1) == nullptr);
  CHECK_EQ(std::string(tourney_key(2)), std::string("nfl_playoffs"));
  CHECK_EQ(std::string(tourney_key(9)), std::string(""));

  // Offered: the window, and not past the end a title game set.
  const int64_t t0 = 1768869000;  // 2026-01-20T00:30Z, the CFP title game's kickoff
  CHECK(tourney_offered(1, 1, 20, t0, 0));
  CHECK(tourney_offered(1, 1, 21, t0 + 86400, t0 + kTourneyLinger));
  CHECK(!tourney_offered(1, 1, 22, t0 + kTourneyLinger, t0 + kTourneyLinger));
  CHECK(!tourney_offered(1, 2, 2, t0, 0));
  int64_t ends[kTourneyCount] = {0, 0, 0};
  CHECK_EQ((int) tourney_rows(1, 10, t0, ends), 3);  // Bowl season and NFL playoffs
  CHECK_EQ((int) tourney_rows(12, 15, t0, ends), 5);  // Bowl season and volleyball
  CHECK_EQ((int) tourney_rows(7, 4, t0, ends), 0);
  ends[0] = t0 - 1;
  CHECK_EQ((int) tourney_rows(1, 10, t0, ends), 2);
  // A saved end from last season ends nothing: Bowl season on 12/15/2026,
  // with 1/22/2026's end still saved, is offered again.
  const int64_t dec15 = 1797336000;  // 2026-12-15T12:00Z
  CHECK(tourney_offered(1, 12, 15, dec15, t0 + kTourneyLinger));
  CHECK(!tourney_offered(1, 1, 22, t0 + kTourneyLinger + 3600, t0 + kTourneyLinger));
  CHECK(!tourney_offered(1, 1, 31, t0 + 11 * 86400, t0 + kTourneyLinger));  // to the window's last day
  CHECK(tourney_offered(1, 1, 31, t0 + kTourneyLinger + kTourneyEndStale + 1, t0 + kTourneyLinger));
  // Every row's window is shorter than kTourneyEndStale, so this season's end holds to its window's close.
  for (uint8_t t = 1; t <= kTourneyCount; t++) {
    const TourneyInfo *i = tourney_info(t);
    int from = i->from_month * 31 + i->from_day, to = i->to_month * 31 + i->to_day;
    int span = to >= from ? to - from : to + 12 * 31 - from;
    CHECK(span * 86400 < kTourneyEndStale / 2);
  }
  // A panel up from one season into the next without a restart: last
  // season's ends no longer count. Volleyball ended 12/23/2025; on
  // 12/15/2026 both December rows are back.
  const int64_t vb_end_2025 = 1766448000;  // 2025-12-23T00:00Z
  const int64_t dec15_2026 = 1797292800;   // 2026-12-15T00:00Z
  int64_t old_ends[kTourneyCount] = {t0 + kTourneyLinger, 0, vb_end_2025};
  CHECK_EQ((int) tourney_rows(12, 15, dec15_2026, old_ends), 5);
  CHECK(!tourney_offered(3, 12, 24, vb_end_2025 + 86400, vb_end_2025));  // the season it ended, still gone
  CHECK(scan_url(League::NCAA, 0, false, 81).find("groups=81&") != std::string::npos);  // FCS

  // Which games count.
  CHECK(tourney_keeps(1, 2, ""));  // Army-Navy, regular season: Bowl season takes every game
  CHECK(tourney_keeps(1, 3, "Bucked Up LA Bowl"));
  CHECK(tourney_keeps(2, 3, "NFC Wild Card Playoffs"));
  CHECK(!tourney_keeps(2, 2, ""));                // week 18
  CHECK(!tourney_keeps(2, 3, "Pro Bowl Games"));  // postseason, left out
  CHECK(tourney_keeps(3, 2, "NCAA Women's Volleyball Championship"));
  CHECK(tourney_keeps(3, 3, "NCAA Women's Volleyball Championship - Semifinal"));
  CHECK(!tourney_keeps(3, 3, ""));
  CHECK(!tourney_keeps(3, 3, "National Invitational Volleyball Championship - Final"));
  CHECK(!tourney_keeps(0, 3, "Super Bowl LX"));

  // Title games.
  CHECK(tourney_title(1, "College Football Playoff National Championship Presented by AT&T"));
  CHECK(!tourney_title(1, "College Football Playoff Semifinal at the Fiesta Bowl"));
  CHECK(!tourney_title(1, "FCS Championship"));
  CHECK(tourney_title(2, "Super Bowl LX"));
  CHECK(!tourney_title(2, "AFC Championship"));
  CHECK(!tourney_title(2, "Pro Bowl Games"));
  CHECK(tourney_title(3, "NCAA Women's Volleyball Championship"));
  CHECK(!tourney_title(3, "NCAA Women's Volleyball Championship - Semifinal"));

  // The round on a card.
  CHECK_EQ(tourney_round("College Football Playoff Quarterfinal at the Rose Bowl Presented by Prudential"),
           std::string("Rose Bowl"));
  CHECK_EQ(tourney_round("College Football Playoff First Round Game"), std::string("CFP First Round"));
  CHECK_EQ(tourney_round("College Football Playoff National Championship Presented by AT&T"),
           std::string("CFP Championship"));
  CHECK_EQ(tourney_round("Kinder's Texas Bowl"), std::string("Texas Bowl"));
  CHECK_EQ(tourney_round("Bucked Up LA Bowl"), std::string("Bucked Up LA Bowl"));
  // 2026's two whose sponsor fills the line before the bowl's own name.
  CHECK_EQ(tourney_round("Sanders Grossman Law Puerto Rico Bowl"), std::string("Puerto Rico Bowl"));
  CHECK_EQ(tourney_round("San Diego County Credit Union Poinsettia Bowl"), std::string("Poinsettia Bowl"));
  CHECK_EQ(tourney_round("FCS Championship - Quarterfinals"), std::string("FCS Quarterfinals"));
  CHECK_EQ(tourney_round("NFC Wild Card Playoffs"), std::string("NFC Wild Card"));
  CHECK_EQ(tourney_round("Super Bowl LX"), std::string("Super Bowl LX"));
  CHECK_EQ(tourney_round("NCAA Women's Volleyball Championship"), std::string("National Championship"));
  CHECK_EQ(tourney_round("NCAA Women's Volleyball Championship - Regional Semifinal"),
           std::string("Regional Semifinal"));
  CHECK_EQ(tourney_round(""), std::string(""));
  CHECK_EQ(tourney_round("Some Extremely Long Sponsored Name Classic Showdown"), std::string("Some Extremely Long"));
  CHECK(tourney_round("Abcdefghijklmnopqrstuvwxyz0123456789").size() == kTourneyRoundMax);

  // The scan with a row playing, on recorded days.
  LiveList live;
  FinalList finals;
  PendingList later;
  int64_t next = 0, title = 0;
  // 12/13/2025, FBS: Army-Navy and the LA Bowl both count.
  std::string fbs = slurp("fixtures/day_ncaa_20251213_fbs.json");
  CHECK(parse_live_games(fbs, live, &next, &finals, &later, nullptr, nullptr, 1, &title));
  CHECK_EQ(finals.size(), (size_t) 2);
  if (finals.size() == 2) {
    CHECK_EQ(std::string(finals[0].round), std::string(""));  // Army-Navy has no headline
    CHECK_EQ(std::string(finals[1].round), std::string("Bucked Up LA Bowl"));
    CHECK_EQ(final_snapshot(finals[1]).game_name, std::string("Bucked Up LA Bowl"));
  }
  CHECK_EQ(title, (int64_t) 0);
  // 12/12/2025, the FCS read: the quarterfinal.
  finals.clear();
  std::string fcs = slurp("fixtures/day_ncaa_20251212_fcs.json");
  CHECK(parse_live_games(fcs, live, &next, &finals, &later, nullptr, nullptr, 1, &title));
  CHECK_EQ(finals.size(), (size_t) 1);
  if (!finals.empty())
    CHECK_EQ(std::string(finals[0].round), std::string("FCS Quarterfinals"));
  // 1/19/2026: the title game, final, sets the row's end.
  finals.clear();
  std::string champ = slurp("fixtures/day_ncaa_20260119_fbs.json");
  CHECK(parse_live_games(champ, live, &next, &finals, &later, nullptr, nullptr, 1, &title));
  CHECK_EQ(title, (int64_t) 1768869000);
  if (!finals.empty())
    CHECK_EQ(std::string(finals[0].round), std::string("CFP Championship"));
  // Without a row: no rounds, no title.
  finals.clear();
  title = 0;
  CHECK(parse_live_games(champ, live, &next, &finals, &later, nullptr, nullptr, 0, &title));
  CHECK_EQ(finals.size(), (size_t) 1);
  if (!finals.empty())
    CHECK_EQ(std::string(finals[0].round), std::string(""));
  CHECK_EQ(title, (int64_t) 0);
  // NFL playoffs: week 18 (1/4/2026, 14 regular-season finals) and the Pro Bowl (2/3/2026) don't count.
  finals.clear();
  std::string wk18 = slurp("fixtures/day_nfl_20260104.json");
  CHECK(parse_live_games(wk18, live, &next, &finals, &later, nullptr, nullptr, 2, &title));
  CHECK_EQ(finals.size(), (size_t) 0);
  CHECK(parse_live_games(wk18, live, &next, &finals, &later));
  CHECK_EQ(finals.size(), (size_t) 14);
  finals.clear();
  std::string pro = slurp("fixtures/day_nfl_20260203.json");
  CHECK(parse_live_games(pro, live, &next, &finals, &later, nullptr, nullptr, 2, &title));
  CHECK_EQ(finals.size(), (size_t) 0);
  CHECK_EQ(title, (int64_t) 0);
  // Volleyball: the 2025 final, season type 2, counts and ends the row.
  finals.clear();
  std::string vb = slurp("fixtures/day_wcvb_20251221.json");
  CHECK(parse_live_games(vb, live, &next, &finals, &later, nullptr, nullptr, 3, &title));
  CHECK_EQ(finals.size(), (size_t) 1);
  if (!finals.empty())
    CHECK_EQ(std::string(finals[0].round), std::string("National Championship"));
  CHECK_EQ(title, (int64_t) 1766349000);
  // 2026's tournament, read 12/3/2026 before its first match: season type 3
  // now, the same headlines. The first day's 18 matches all count, from the
  // read without a group the scan does; the final is the bare title and
  // ends nothing before it is played.
  live.clear();
  finals.clear();
  later.clear();
  next = title = 0;
  std::string vb1 = slurp("fixtures/day_wcvb_20261203.json");
  CHECK(parse_live_games(vb1, live, &next, &finals, &later, nullptr, nullptr, 3, &title));
  CHECK(live.empty());
  CHECK(finals.empty());
  CHECK(!later.empty());
  for (const auto &p : later)
    CHECK_EQ(std::string(p.round), std::string("First Round"));
  CHECK(next != 0);
  CHECK_EQ(title, (int64_t) 0);
  PendingList later_all;
  int64_t next_all = 0;
  CHECK(parse_live_games(vb1, live, &next_all, &finals, &later_all));
  CHECK_EQ(later.size(), later_all.size());  // nothing of the day's left out
  CHECK_EQ(next, next_all);
  // A neutral site: ESPN still lists a home side, and the Next card says
  // "vs" there, "at" on a campus. The first round's matches kept here are
  // the seeds' campus ones; Connecticut and Michigan on 11/6 are at a
  // neutral site, the rest of that day's games on a campus.
  PendingList mcbb;
  live.clear();
  int64_t next_mcbb = 0;
  std::string mcbb_day = slurp("fixtures/day_mcbb_20261106.json");
  CHECK(parse_live_games(mcbb_day, live, &next_mcbb, &finals, &mcbb));
  int neutral = 0, campus = 0;
  for (const PendingList *list : {&later_all, &mcbb})
    for (const auto &p : *list) {
      CHECK_EQ(recap_matchup(p), p.away_abbr + (p.neutral ? " vs " : " at ") + p.home_abbr);
      CHECK_EQ(pending_snapshot(p).neutral_site, p.neutral);
      (p.neutral ? neutral : campus)++;
      if (p.away_abbr == "CONN")
        CHECK_EQ(recap_matchup(p), std::string("CONN vs MICH"));
      if (p.away_abbr == "SEMO")
        CHECK_EQ(recap_matchup(p), std::string("SEMO at LOU"));
    }
  CHECK_EQ(neutral, 1);
  CHECK(campus > 0);
  later.clear();
  next = 0;
  std::string vbf = slurp("fixtures/day_wcvb_20261220.json");
  CHECK(parse_live_games(vbf, live, &next, &finals, &later, nullptr, nullptr, 3, &title));
  CHECK_EQ(later.size(), (size_t) 1);
  if (!later.empty())
    CHECK_EQ(std::string(later[0].round), std::string("National Championship"));
  CHECK_EQ(title, (int64_t) 0);

  // NFL playoffs on ESPN's own text: the wild card round counts and names its
  // round, the Super Bowl final ends the row (2026-02-08T23:30Z).
  finals.clear();
  title = 0;
  std::string wc = slurp("fixtures/scoreboard_nfl_wild_card.json");
  CHECK(parse_live_games(wc, live, &next, &finals, &later, nullptr, nullptr, 2, &title));
  CHECK_EQ(finals.size(), (size_t) 2);
  for (const auto &f : finals)
    CHECK_EQ(std::string(f.round), std::string("NFC Wild Card"));
  CHECK_EQ(title, (int64_t) 0);
  finals.clear();
  std::string sb = slurp("fixtures/scoreboard_nfl_super_bowl.json");
  CHECK(parse_live_games(sb, live, &next, &finals, &later, nullptr, nullptr, 2, &title));
  CHECK_EQ(finals.size(), (size_t) 1);
  if (!finals.empty())
    CHECK_EQ(std::string(finals[0].round), std::string("Super Bowl LX"));
  CHECK_EQ(title, (int64_t) 1770593400);
  // The Super Bowl under another row's rule ends nothing.
  title = 0;
  finals.clear();
  CHECK(parse_live_games(sb, live, &next, &finals, &later, nullptr, nullptr, 1, &title));
  CHECK_EQ(title, (int64_t) 0);

  // A title game still being played ends nothing: the same recorded games
  // with their status set back to in progress.
  auto in_play = [](std::string s) {
    for (size_t at; (at = s.find("\"state\":\"post\"")) != std::string::npos;)
      s.replace(at, 14, "\"state\":\"in\"");
    for (size_t at; (at = s.find("\"completed\":true")) != std::string::npos;)
      s.replace(at, 16, "\"completed\":false");
    return s;
  };
  const struct {
    uint8_t t;
    const char *file;
  } titles[] = {{1, "fixtures/day_ncaa_20260119_fbs.json"},
                {2, "fixtures/scoreboard_nfl_super_bowl.json"},
                {3, "fixtures/day_wcvb_20251221.json"}};
  for (const auto &c : titles) {
    live.clear();
    finals.clear();
    later.clear();
    title = 0;
    std::string doc = in_play(slurp(c.file));
    CHECK(parse_live_games(doc, live, &next, &finals, &later, nullptr, nullptr, c.t, &title));
    CHECK_EQ(title, (int64_t) 0);
    CHECK_EQ(live.size(), (size_t) 1);  // the title game, live, still on the row
  }

  // Each row's end, from the kickoff read off its title game above: still in
  // Playing the next day, gone kTourneyLinger after kickoff, though its date
  // window is still open (the title game ends it, not the window).
  const struct {
    uint8_t t;
    int64_t kickoff;
    int month, day;  // local, the evening the row goes
  } ends_read[] = {{1, 1768869000, 1, 21},   // CFP title game 1/19/2026 (Central)
                   {2, 1770593400, 2, 10},   // Super Bowl LX 2/8/2026
                   {3, 1766349000, 12, 23}};  // volleyball final 12/21/2025
  for (const auto &e : ends_read) {
    CHECK(tourney_window(e.t, e.month, e.day));
    CHECK(tourney_offered(e.t, e.month, e.day, e.kickoff + 86400, e.kickoff + kTourneyLinger));
    CHECK(!tourney_offered(e.t, e.month, e.day, e.kickoff + kTourneyLinger, e.kickoff + kTourneyLinger));
    int64_t ended[kTourneyCount] = {0, 0, 0};
    ended[e.t - 1] = e.kickoff + kTourneyLinger;
    CHECK_EQ((int) ((tourney_rows(e.month, e.day, e.kickoff + kTourneyLinger, ended) >> (e.t - 1)) & 1u), 0);
  }

  // A favorite outside the tournament: its live game and kickoff still count,
  // nothing else of the day's does (10/17/2026, regular season, under the
  // NFL playoffs' rule). 245 is live, 61 kicks off first of the games to come.
  live.clear();
  finals.clear();
  later.clear();
  next = title = 0;
  int64_t watched = 0;
  std::vector<uint32_t> watch = {245, 61};
  std::string oct = slurp("fixtures/day_ncaa_20261017.json");
  CHECK(parse_live_games(oct, live, &next, &finals, &later, &watch, &watched, 2, &title));
  CHECK_EQ(live.size(), (size_t) 1);
  if (!live.empty())
    CHECK(live[0].away_id == 245 || live[0].home_id == 245);
  CHECK_EQ(watched, (int64_t) 1792265400);
  CHECK_EQ(next, (int64_t) 0);
  CHECK(later.empty());
  CHECK(finals.empty());
  // Nobody watched: nothing at all.
  live.clear();
  CHECK(parse_live_games(oct, live, &next, &finals, &later, nullptr, nullptr, 2, &title));
  CHECK(live.empty());

  // A league read for a playlist's or a tournament row's teams alone: their
  // games are all it has, live, to come and next (watched_only). 245 is live
  // and 96 plays at 23:30Z, the last of the five games to come.
  live.clear();
  next = watched = 0;
  watch = {245, 96};
  CHECK(parse_live_games(oct, live, &next, &finals, &later, &watch, &watched, 0, nullptr, true));
  CHECK_EQ(live.size(), (size_t) 1);
  CHECK_EQ(next, (int64_t) 1792279800);
  CHECK_EQ(watched, (int64_t) 1792279800);
  CHECK_EQ(later.size(), (size_t) 1);
  if (!later.empty())
    CHECK(later[0].away_id == 96 || later[0].home_id == 96);
  CHECK(finals.empty());
  // Read whole, the same day has all three live and five to come.
  live.clear();
  later.clear();
  CHECK(parse_live_games(oct, live, &next, &finals, &later, &watch, &watched, 0, nullptr, false));
  CHECK_EQ(live.size(), (size_t) 3);
  CHECK_EQ(later.size(), (size_t) 5);
  CHECK_EQ(next, (int64_t) 1792265400);
  // Its finals too: Wild Card weekend, for one of the teams in it.
  live.clear();
  finals.clear();
  later.clear();
  CHECK(parse_live_games(wc, live, &next, &finals, nullptr));
  CHECK_EQ(finals.size(), (size_t) 2);
  const uint32_t played = finals.empty() ? 0 : finals[0].home_id;
  finals.clear();
  watch = {played};
  CHECK(parse_live_games(wc, live, &next, &finals, nullptr, &watch, &watched, 0, nullptr, true));
  CHECK_EQ(finals.size(), (size_t) 1);
  if (!finals.empty())
    CHECK_EQ(finals[0].home_id, played);
  // With no team of theirs in it, nothing.
  finals.clear();
  watch = {0};
  CHECK(parse_live_games(wc, live, &next, &finals, nullptr, &watch, &watched, 0, nullptr, true));
  CHECK(parse_live_games(wc, live, &next, &finals, nullptr, nullptr, nullptr, 0, nullptr, true));
  CHECK(finals.empty() && live.empty());

  // The tickers carry the round.
  Pending p;
  p.league = (uint8_t) League::NCAA;
  snprintf(p.round, sizeof(p.round), "%s", "Rose Bowl");
  p.tv = "ESPN";
  CHECK_EQ(recap_later_ticker(p, "Later today", "Today 3:00 PM"),
           std::string("Later today's college games | Rose Bowl | Today 3:00 PM | ESPN"));
  CHECK_EQ(pending_snapshot(p).game_name, std::string("Rose Bowl"));
  p.round[0] = '\0';
  CHECK_EQ(recap_later_ticker(p, "Later today", "Today 3:00 PM"), std::string("Later today's college games | Today 3:00 PM | ESPN"));
}

// The hockey clock row's words and the records beside them, in columns worked
// out by hand: "End of 2nd" is 34 to 93, a 7-letter record 0 to 35.
static void test_hockey_records_fit() {
  struct Case {
    const char *clock, *team, *opp, *shown;
    bool records;
  };
  static const Case kCases[] = {
      {"End of 2nd", "12-10-2", "9-8-1", "End 2nd", true},     {"End of 2nd", "9-8-1", "12-10-2", "End 2nd", true},
      {"End of 2nd", "10-9-2", "9-10-1", "End of 2nd", true},  {"End of OT", "12-10-2", "", "End of OT", true},
      {"End of 1st", "100 pts", "70 pts", "End 1st", true},    {"End of 1st", "10-10-10", "7-4-2", "End 1st", true},
      {"End of OT", "10-10-10", "7-4-2", "End OT", true},      {"End 2OT", "10-10-10", "7-4-2", "End 2OT", true},
      {"12:30 3rd", "12-10-2", "16-11-3", "12:30 3rd", true},  {"12:30 3rd", "10-10-10", "7-4-2", "12:30 3rd", false},
      {"End of 2nd", "", "", "End of 2nd", true},
  };
  for (const Case &c : kCases) {
    std::string clock = c.clock;
    CHECK(fit_hockey_records(clock, c.team, c.opp) == c.records);
    CHECK_EQ(clock, std::string(c.shown));
  }
  CHECK(record_box(7) == 36 && record_box(8) == 40);
}

// Team records during games (records.h): the records under the logos show
// before the start, after the final and at a break, and step aside while
// the clock runs, unless the owner picked Always or Never. Each read is a
// recorded ESPN document; the break or play in it is ESPN's own status.
static void test_records_on_board() {
  const RecordsLive kBreaks = RecordsLive::BREAKS, kAlways = RecordsLive::ALWAYS, kNever = RecordsLive::NEVER;
  auto check = [&](const GameSnapshot &g, bool at_breaks, const char *what) {
    CHECK(g.valid);
    if (records_on_board(g, kBreaks) != at_breaks)
      fprintf(stderr, "  records at breaks: %s (%s)\n", what, g.short_detail.c_str());
    CHECK(records_on_board(g, kBreaks) == at_breaks);
    // Always is the screen from before the setting; Never hides them for
    // the whole live game, breaks included.
    CHECK(records_on_board(g, kAlways));
    CHECK(records_on_board(g, kNever) == (g.state != GameState::IN));
  };

  // College football, one Saturday's scoreboard: play, the end of a
  // quarter, halftime, a final and a game still to start.
  std::string cfb = slurp("fixtures/scoreboard_ncaa_live.json");
  GameSnapshot f;
  CHECK(parse_scoreboard_str(cfb, "401856667", 251, f));
  CHECK_EQ(f.short_detail, std::string("6:00 - 4th"));
  check(f, false, "football in play");
  CHECK(parse_scoreboard_str(cfb, "401856777", 2132, f));
  CHECK_EQ(f.short_detail, std::string("End of 3rd"));
  check(f, true, "football, end of the 3rd");
  CHECK(parse_scoreboard_str(cfb, "401862694", 2429, f));
  CHECK_EQ(f.short_detail, std::string("Halftime"));
  check(f, true, "football halftime");
  CHECK(parse_scoreboard_str(cfb, "401858432", 194, f));
  CHECK(f.state == GameState::POST);
  check(f, true, "football final");
  CHECK(parse_scoreboard_str(cfb, "401856668", 245, f));
  CHECK(f.state == GameState::PRE);
  check(f, true, "football before kickoff");

  // Hockey, the sport the crowding was seen in (a three-part W-L-OTL):
  // play, ESPN's "End of 1st", and the late intermission when ESPN has
  // already moved on to the next period at 20:00.
  GameSnapshot h = nhl_event("fixtures/event_nhl_live.json", kJets);
  CHECK(!h.team_record.empty());
  check(h, false, "hockey in play");
  check(nhl_event("fixtures/event_nhl_end.json", kPenguins), true, "hockey intermission");
  check(nhl_event("fixtures/event_nhl_late_intermission.json", 21), true, "hockey late intermission");
  check(nhl_event("fixtures/event_nhl_faceoff.json", kAvalanche), false, "hockey after the faceoff");
  check(nhl_event("fixtures/event_nhl_final.json", kCapitals), true, "hockey final");

  // Basketball: play, the end of a quarter, halftime.
  check(hoops_event("fixtures/event_nba_live.json", kPacers), false, "NBA in play");
  check(hoops_event("fixtures/event_nba_end.json", kThunder), true, "NBA end of a quarter");
  check(hoops_event("fixtures/event_wnba_half.json", kLiberty), true, "WNBA halftime");

  // Baseball: a half inning under way, and the end of one. The middle of
  // an inning is a break too ("Mid 5th"), made from the top's read.
  GameSnapshot b = mlb_event("fixtures/event_mlb_top.json", kBraves);
  check(b, false, "baseball, top of an inning");
  check(mlb_event("fixtures/event_mlb_end.json", kBraves), true, "baseball, end of an inning");
  b.mlb.half = Half::MID;
  check(b, true, "baseball, middle of an inning");

  // Soccer: halftime, and the second half under way.
  check(soccer_event("fixtures/event_soccer_halftime.json", kVasco), true, "soccer halftime");
  check(soccer_event("fixtures/event_soccer_second_half.json", kMirassol), false, "soccer second half");

  // No game: nothing hides them (the page shows no game layout anyway).
  GameSnapshot none;
  CHECK(!none.valid);
  CHECK(records_on_board(none, kNever));

  // The set key's words, and a stored value from newer firmware.
  CHECK_EQ(std::string(records_live_word(kBreaks)), std::string("breaks"));
  CHECK_EQ(std::string(records_live_word(kAlways)), std::string("always"));
  CHECK_EQ(std::string(records_live_word(kNever)), std::string("never"));
  CHECK_EQ(records_live_parse("always"), 1);
  CHECK_EQ(records_live_parse("Always"), -1);
  CHECK(records_live_from_stored(0) == kBreaks);
  CHECK(records_live_from_stored(2) == kNever);
  CHECK(records_live_from_stored(3) == kBreaks);
}

int main() {
  test_settings_change();
  test_urls();
  test_iso();
  test_team_parse();
  test_scoreboard_live();
  test_scoreboard_post();
  test_event_live();
  test_control_characters();
  test_nfl_overtime();
  test_event_matches_scoreboard();
  test_scoreboard_pre_nfl();
  test_splash();
  test_status_text();
  test_no_game_text();
  test_clock_reread();
  test_wrap_stamps();
  test_captive();
  test_dead_link();
  test_ha_status_text();
  test_short_game_name();
  test_kickoff_label();
  test_live_games();
  test_upcoming();
  test_clock_text();
  test_clock_detail();
  test_color();
  test_favorites();
  test_rival_favorites();
  test_last_live();
  test_fav_read_due();
  test_fav_side_polled();
  test_fav_old_news();
  test_fav_look_every();
  test_fav_failed_reads();
  test_fav_final_then_game();
  test_fav_final_off_board();
  test_fav_final_late();
  test_fav_action();
  test_take_over();
  test_followed_favorite();
  test_schedule_league();
  test_schedule_due();
  test_team_step();
  test_late_starts();
  test_no_live_rescan();
  test_game_viz();
  test_win_swing();
  test_row_text();
  test_story();
  test_play_pair();
  test_story_rows();
  test_play_rows();
  test_story_box();
  test_row_shape();
  test_story_sides();
  test_row_forms();
  test_play_blocks();
  test_live_scan_clock();
  test_team_cache();
  test_live_cache();
  test_boot_hold();
  test_rotate_minutes();
  test_mlb_urls();
  test_mlb_team();
  test_mlb_live();
  test_mlb_pre_post();
  test_mlb_splash();
  test_mlb_home_run();
  test_favorites_filters();
  test_soccer_urls();
  test_soccer_team();
#if LEAGUE_NWSL()
  test_nwsl();
#endif
  test_soccer_pre();
  test_soccer_live();
  test_soccer_finals();
  test_soccer_splash();
  test_soccer_text_helpers();
  test_soccer_cups();
  test_lookahead();
  test_tbd_kickoff();
  test_game_day_morning();
  test_kickoff_midnight();
  test_nhl_urls();
  test_nhl_team();
  test_nhl_live();
  test_nhl_late_intermission();
  test_hockey_records_fit();
  test_records_on_board();
  test_nhl_pre_post();
  test_nhl_row();
  test_pregame_extras();
  test_nhl_splash();
  test_nba_urls();
#if LEAGUE_GLEAGUE()
  test_gleague();
  test_story_no_clock();
#endif
  test_nba_team();
  test_nba_live();
  test_wnba_live();
  test_nba_pre_post();
  test_nba_splash();
  test_mcbb_urls();
  test_mcbb();
  test_wcbb_urls();
  test_wcbb();
  test_logo_url_matches_game();
  checks++;
  failures += run_football_golden();
  test_logo_lru();
  test_logo_backoff();
  test_json_allocator();
  test_timezone_index();
  test_us_browser_zones();
  test_postseason();
  test_bowl_team();
  test_badge();
  test_demo();
  test_recap();
  test_tourney();
  test_recap_walk();
  test_recap_day_words();
  test_later_today();
  test_shootout_final();
  test_league_days();
  test_backoff();
  test_byte_source();
  test_gzip();
  test_cup_backoff();
  test_fav_side_polls();
  test_reread_after_poll();
  test_reread_fav_after_poll();
  test_team_read_first();
  test_fav_turns();
  test_scan_for_gone_game();
  test_gone_game_waits();
  test_two_gone_games_back_off();
  test_poll_says_gone();
  test_auto_update();
  test_update_nudge();
  test_update_schedule();
  test_update_check();
  test_update_mark();
  test_boot_log();
  test_boot_dark();
  test_health_json();
  test_read_age();
  test_backoff_wait();
  test_heat_guard();
  test_power_log();
  test_power_dip();
  test_guarded_brightness();
  test_night();
  test_wake();
  test_offseason();
  test_countdown();
  test_rankings();
  test_golf();
  test_golf_weeks();
  test_golf_stream();
  test_panel_text();
  test_prefs_sync();
  test_state_build_gate();
  test_message();
  test_news();
  test_season();
  test_weather();
  test_kickoff_weather();
  test_regulatory();
  test_wifi_history();
  test_ha_events();
  test_ha_events_after_away();
  test_ha_game_events();
  test_ha_wild_period();
  test_ha_suspended_resumes();
  test_wild_period_interest();
  test_ha_pregame();
  test_ha_events_stale();
  test_ha_events_after_correction();
  test_ha_fields();
  test_line_score();
  test_game_leaders();
  test_leaders_book();
  test_score_log();
  test_score_log_back();
#if LEAGUE_UFL()
  test_ufl();
#endif
  test_best_game();
  test_live_scan();
  test_league_bits();
  test_best_game_switch();
  failures += run_set_tests(checks);
  failures += run_fx_tests(checks);
  failures += run_fx_theme_tests(checks);
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
