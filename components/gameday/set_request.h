// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The device page's POST /gameday/set: which keys it takes, what each value
// means and where it is clamped or refused, and the leagues each live mode
// scans.
// Pure, no ESPHome includes, so the host tests cover it and check the same
// table as tests/web/mock_device.py (tests/fixtures/set_cases.json).
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "cards.h"
#include "countdown.h"
#include "fav_names.h"
#include "golf.h"
#include "flights.h"
#include "flights_settings.h"
#include "hook.h"
#include "leaderboards.h"
#include "league_mask.h"
#include "league_switches.h"
#include "leagues.h"
#include "live_sports.h"
#include "message.h"
#include "night.h"
#include "own_address.h"
#include "../panel_layout/panel_shape.h"
#include "golf_settings.h"
#include "racing_board.h"
#include "racing_settings.h"
#include "records.h"
#include "team_up.h"
#include "startup.h"
#include "teams.h"
#include "timezones.h"
#include "tourney.h"
#include "ufc_settings.h"
#include "wake.h"
#include "weather.h"

namespace espn {

// In the order the firmware applies them, whatever order the request uses.
constexpr const char *kSetKeys[] = {"mode",   "rotate",   "rotsec",   "fav1",   "fav2",    "fav3",
                                    "fav4",   "tz",       "tzauto", "down",    "play",    "odds",
                                    "opp",    "panels",   "bootaddr", "lockon", "release", "collide",
                                    "favs",   "today",    "live",   "livesp", "games", "gameslook", "autoupd", "count",   "match",
                                    "beta",   "countdown", "top25", "cdname", "cddate", "gameleaders", "msg",
                                    "msgurl",
                                    "msgevery", "best",   "jump",   "banner",  "leaders", "night",
                                    "nightstart", "nightend", "nightscreen", "nightlevel", "favtake",
                                    "nick",   "addr",   "lists",    "list",   "sport",   "tourney", "hook",    "pregame",
                                    "news",   "town",     "wxon",     "wxunit",   "wxline",   "wxlook",   "wxsrc",   "wxkey",   "clklook", "clkdate", "clkwx", "flrad",   "flface",  "fllook",  "fllooks", "flside", "flrare", "flkind", "flempty", "fliss", "flevery", "flrx",
                                    "flkey",  "cards",    "leaderboards", "wake",     "wakelead",
                                    "after",   "holidayfx", "takeover", "remote1", "remote2", "remote3", "remote4", "celebrate",
                                    "field",   "winbar",  "spark",   "records", "bigplays", "keepfav", "fxlists", "fxlist",
                                     "rots", "rot", "rotgo", "rothold",
                                     "f1scenes", "f1moments", "f1driver", "f1look", "celebnow", "golfscenes", "golflook", "walk",
                                     "golfmoments", "hometeams", "offer", "big", "scores", "catchup", "serpentine",
                                     "ufccards", "ufcfighters", "teamword", "teamup", "teamask",
                                     "tv_delay", "tv_sync", "tv_pick", "tv_reject",
#if LEAGUE_NASCAR()
                                     "nascardriver",
#endif
#if LEAGUE_INDYCAR()
                                     "indycardriver",
#endif
#if LEAGUE_PFL()
                                     "pflcards",
#endif
                                    };

// Set keys that do something once rather than hold a setting, so the
// settings backup (settings_doc.h) has nothing of theirs to write or restore:
// keepfav, fxlist, which effect playlist plays now (like Showing, not kept),
// rot, rotgo and rothold, whether the rotation is on, the row it goes to and
// the one it keeps up (the same),
// tourney, a tournament row that is only there while its tournament is on,
// celebnow, a celebration played now (celeb_now.h), walk, the setup
// screen while a phone's setup walkthrough is open (walk.h), hometeams,
// the count its Where's home shows, teamask, an answer to an offer, and
// tv_sync, tv_pick and tv_reject, My TV just showed it and the answers to it.
inline bool set_key_once(const char *k) {
  return strcmp(k, "keepfav") == 0 || strcmp(k, "fxlist") == 0 || strcmp(k, "tourney") == 0 ||
         strcmp(k, "celebnow") == 0 || strcmp(k, "walk") == 0 || strcmp(k, "hometeams") == 0 ||
         strcmp(k, "offer") == 0 || strcmp(k, "rot") == 0 || strcmp(k, "rotgo") == 0 || strcmp(k, "rothold") == 0 ||
         strcmp(k, "teamask") == 0 || strcmp(k, "tv_sync") == 0 || strcmp(k, "tv_pick") == 0 ||
         strcmp(k, "tv_reject") == 0;
}

// Set keys whose value is a secret: never in the state document or the
// settings backup. flkey, the owner's adsb.lol key, wxkey, their weather
// source's, and teamword, Team up's team word; the state says only whether
// one is set (flkey_set, wxkey_set, teamword_set).
inline bool set_key_secret(const char *k) {
  return strcmp(k, "flkey") == 0 || strcmp(k, "wxkey") == 0 || strcmp(k, "teamword") == 0;
}

// The Flights page's receiver address and adsb.lol key (flights.h), and the
// weather source's key: at most
// this many bytes of printable ASCII with no spaces; "" clears either.
constexpr int kFlTextMax = 63;

inline bool fl_text_ok(const std::string &v) {
  if (v.size() > (size_t) kFlTextMax)
    return false;
  for (char c : v)
    if (c <= ' ' || c > '~')
      return false;
  return true;
}

// FAVORITES (4) follows the favorites list; LIVE (5) follows live games in
// the leagues of the live mask. Modes 1-3 are the football-only live modes
// from before, kept for panels that saved them. 0 was My team, which
// Favorites replaced: a saved or sent 0 reads as Favorites (read_mode).
enum class Mode : uint8_t { LIVE_NFL = 1, LIVE_NCAA = 2, LIVE_ANY = 3, FAVORITES = 4, LIVE = 5 };

// The modes parse_set and a saved setting take, 0 to kModeCount - 1.
constexpr int kModeCount = 6;
static_assert((int) Mode::LIVE + 1 == kModeCount, "parse_set takes modes 0 to kModeCount - 1");

// A mode number from the page, an app, a backup or flash, as the panel runs
// it: My team's 0 is Favorites. -1 when it is out of range.
inline int read_mode(int m) {
  if (m < 0 || m >= kModeCount)
    return -1;
  return m == 0 ? (int) Mode::FAVORITES : m;
}

constexpr int kLockonMinMinutes = 5;
constexpr int kLockonMaxMinutes = 120;
constexpr int kReleaseMinSeconds = 30;
constexpr int kReleaseMaxSeconds = 3600;

inline int clamp_lockon_minutes(int minutes) {
  return minutes < kLockonMinMinutes ? kLockonMinMinutes : minutes > kLockonMaxMinutes ? kLockonMaxMinutes : minutes;
}

inline int clamp_release_seconds(int seconds) {
  return seconds < kReleaseMinSeconds ? kReleaseMinSeconds : seconds > kReleaseMaxSeconds ? kReleaseMaxSeconds : seconds;
}

// Sync with my TV: how long the board's game can be held back (tv_delay.h).
constexpr int kTvDelayMinSeconds = 0;
constexpr int kTvDelayMaxSeconds = 90;
constexpr int kTvPickMax = 16;  // the plays tv_pick can choose from

inline int clamp_tv_delay(int seconds) {
  return seconds < kTvDelayMinSeconds ? kTvDelayMinSeconds : seconds > kTvDelayMaxSeconds ? kTvDelayMaxSeconds : seconds;
}

#if LEAGUE_UCL() || LEAGUE_UEL()
// A club picked in the Champions League or the Europa League is followed in
// its own league when this firmware has that: every game it plays, the cup's
// too, and never the same club twice.
inline uint8_t own_league(uint8_t league, uint32_t id) {
  if (league != (uint8_t) League::UCL && league != (uint8_t) League::UEL)
    return league;
  for (const Team &t : kTeams)
    if (t.espn_id == id && t.league != League::UCL && t.league != League::UEL && same_clubs((uint8_t) t.league, league))
      return (uint8_t) t.league;
  return league;
}
#endif

// "nfl:6" -> league + id. False for "none"/"" (id 0) or garbage.
inline bool parse_team_ref(const std::string &v, uint8_t &league, uint32_t &id) {
  league = 0;
  id = 0;
  size_t colon = v.find(':');
  if (colon == std::string::npos)
    return false;
  std::string lg = v.substr(0, colon);
  id = (uint32_t) strtoul(v.c_str() + colon + 1, nullptr, 10);
  const LeagueInfo *info = league_by_key(lg.c_str());
  if (info == nullptr)
    return false;
  league = (uint8_t) info->league;
#if LEAGUE_UCL() || LEAGUE_UEL()
  league = own_league(league, id);
#endif
  return id != 0;
}

inline bool known_team(uint8_t league, uint32_t id) {
  // A golf favorite is a golfer, by ESPN athlete id. A tour's field changes
  // every week, so golfers are not a table the firmware can check against:
  // any athlete id counts, and the leaderboard read simply never pins one
  // who is not in this week's field.
  if (league < kLeagueCount && golf_league((League) league))
    return id != 0;
  for (size_t t = 0; t < kTeamCount; t++)
    if ((uint8_t) kTeams[t].league == league && kTeams[t].espn_id == id)
      return true;
  return false;
}

// "mlb,nhl" -> a bit per league. Unknown keys and leaderboard leagues are
// skipped, so a list of only those, like "" or "pga", is 0: back to auto.
inline LeagueMask live_mask_from_keys(const std::string &keys) {
  LeagueMask mask = 0;
  size_t start = 0;
  while (start < keys.size()) {
    size_t comma = keys.find(',', start);
    std::string key = keys.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
    start = comma == std::string::npos ? keys.size() : comma + 1;
    const LeagueInfo *info = league_by_key(key.c_str());
    if (info != nullptr && !leaderboard_sport(info->sport))
      mask |= league_bit(info->league);
  }
  return mask;
}

// A Live games mask without its leaderboard leagues, for one saved before
// they were left out.
inline LeagueMask live_mask_games(LeagueMask mask) { return game_leagues(mask) | missing_leagues(mask); }

// Live games' mask once the owner picked `picked` here, 0 for auto: a league
// only other firmware has stays picked, until auto clears them all.
inline LeagueMask live_mask_after(LeagueMask before, LeagueMask picked) {
  return picked == 0 ? 0 : picked | missing_leagues(before);
}

// No team picked: Favorites with no favorite set. Any Live mode counts as a
// choice. The panel then runs Live games over no_team_leagues() and the
// state document's live list is that set.
inline bool no_team_default(uint8_t mode, bool have_favorite) {
  return mode == (uint8_t) Mode::FAVORITES && !have_favorite;
}

// The leagues a panel with no team picked scans, in kLeagues order: a set of
// its own, so a league added to kLeagues costs such a panel no read. Men's
// college basketball is read as ESPN's Top 25 slate there (scan_url's
// top25), not all of Division I.
constexpr League kNoTeamLeagues[] = {League::NFL,  League::NCAA, League::MLB,  League::MLS,  League::EPL,
                                     League::NWSL, League::NBA,  League::WNBA, League::MCBB, League::WCBB,
                                     League::NHL,  League::WCVB, League::MCHK};
inline std::vector<League> no_team_leagues() {
  std::vector<League> out;
  for (League l : kNoTeamLeagues)
    if (league_info(l) != nullptr)
      out.push_back(l);
  return out;
}

// The game leagues mask names, in kLeagues order. A mask that names none of
// this firmware's is auto: each favorite's league. Leaderboard leagues are
// left out, so a panel that follows only a golfer names none.
inline std::vector<League> live_mask_leagues(LeagueMask mask, const std::vector<uint8_t> &fav_leagues) {
  mask = game_leagues(mask);
  if (mask == 0)
    for (uint8_t l : fav_leagues)
      mask |= game_leagues(league_bit(l));
  std::vector<League> out;
  for (const auto &l : kLeagues)
    if (mask & league_bit(l.league))
      out.push_back(l.league);
  return out;
}

// Live games with no league picked and no favorite to follow reads what a
// panel with no team picked reads (no_team_leagues), Top 25 slate included,
// so tapping Live games on a new panel keeps what it was already showing.
// fav_mask is a bit per favorite's league. Allocates nothing: the Top 25
// card asks it every 250 ms (top25_slots_).
inline bool live_every_league(LeagueMask mask, LeagueMask fav_mask) { return game_leagues(mask | fav_mask) == 0; }

// The leagues Live mode scans, in kLeagues order: live_mask_leagues, or
// no_team_leagues when that names none (live_every_league).
inline std::vector<League> live_leagues(LeagueMask mask, const std::vector<uint8_t> &fav_leagues) {
  std::vector<League> out = live_mask_leagues(mask, fav_leagues);
  return out.empty() ? no_team_leagues() : out;
}

// The leagues a mode's scan reads, in the order it reads them, and so the
// leagues its finals rotation covers. live is Live games' own list
// (live_leagues above, or no_team_leagues for the no-team default). A mode
// that follows teams (Favorites) scans none. Leaderboard leagues are never
// scanned: a tour's scoreboard is a leaderboard, and the scan would read
// its first golfers as a game's two teams.
inline std::vector<League> scan_leagues(uint8_t mode, const std::vector<League> &live) {
  switch ((Mode) mode) {
    case Mode::LIVE_NFL:
      return {League::NFL};
    case Mode::LIVE_NCAA:
      return {League::NCAA};
    case Mode::LIVE_ANY:
      return {League::NFL, League::NCAA};
    case Mode::LIVE: {
      std::vector<League> out;
      for (League l : live)
        if (!leaderboard_league(l))
          out.push_back(l);
      return out;
    }
    default:
      return {};
  }
}

// scan_leagues() as a bit per League, from Live games' own leagues as bits.
// Allocates nothing.
inline LeagueMask scan_league_bits(uint8_t mode, LeagueMask live) {
  const LeagueMask nfl = league_bit(League::NFL), ncaa = league_bit(League::NCAA);
  switch ((Mode) mode) {
    case Mode::LIVE_NFL:
      return nfl;
    case Mode::LIVE_NCAA:
      return ncaa;
    case Mode::LIVE_ANY:
      return nfl | ncaa;
    case Mode::LIVE:
      return live_mask_games(live);
    default:
      return 0;
  }
}

// What Live games reads: its leagues, and whether college basketball is the
// Top 25's games (live_every_league) or all of Division I.
struct LiveReads {
  std::vector<League> leagues;
  bool top25{false};
};

// Live games went from before to after (its list, or with the list on auto
// the favorites it follows). True when the scan now reads other games, so the
// board has to drop what the old ones put up and scan again: other leagues,
// or the same ones with college basketball's other list. A mode that doesn't
// read the list never does.
inline bool live_scan_changed(uint8_t mode, const LiveReads &before, const LiveReads &after) {
  const std::vector<League> now = scan_leagues(mode, after.leagues);
  if (scan_leagues(mode, before.leagues) != now)
    return true;
  if (before.top25 == after.top25)
    return false;
  for (League l : now)
    if (top25_slate_league(l))
      return true;
  return false;
}

// What a WizMote button 1 to 4 does (wizmote.yaml, remote_number). Each
// starts at its own favorite (button n is favorite n) and stays there until
// the owner sets it; nothing in the firmware moves it. As text, in set
// requests, the state document and the settings backup:
//   fav              the button's own favorite (its default)
//   team:nfl:6       a team, followed wherever it moves in the favorites; one
//                    that isn't a favorite joins them as a button-only team
//   list:<name>      one of the owner's playlists, by name
//   sport:football   a sport row (playlists.h), football to soccer
//   all              All favorites
//   live             Live games, with the leagues it has
//   league:nfl       Live games in that league only, leaving the owner's
//                    own Live games leagues as they are
//   none             nothing
//   scoreboard       Showing: the Scoreboard
//   clock            Showing: the Clock
//   smartboard       Showing: the Smart board
//   fx:Rain,Party,128,200
//                    Showing: Effects, with this effect, palette, speed and
//                    intensity. Only the effect is needed: the palette
//                    defaults to Default, speed and intensity to 128.
//   fxlist:<name>    Showing: Effects, playing one of the effect playlists
//                    (fx_playlists.h) by name from its start
//   keep             Keep score (keep_score.h): a new game of the kind last
//                    played, over whatever is showing
// The pages (scoreboard to fxlist:) pick what Showing shows; the rest pick
// what the panel follows. A button whose team, playlist, sport row, effect
// or effect playlist is gone does what its default does, and the state says
// so (playlists.h remote_resolve).
enum class RemoteKind : uint8_t {
  FAVORITE = 0,
  TEAM = 1,
  LIST = 2,
  SPORT = 3,
  ALL = 4,
  NONE = 5,
  LIVE = 6,
  SCOREBOARD = 7,
  CLOCK = 8,
  SMART = 9,
  EFFECTS = 10,
  LEAGUE = 11,
  FXLIST = 12,
  KEEP = 13,
};
// The highest kind this firmware knows; a saved button past it (flash from a
// newer build) goes back to its own favorite at boot.
constexpr uint8_t kRemoteKindLast = (uint8_t) RemoteKind::KEEP;
constexpr size_t kRemoteNameMax = 16;  // a playlist's or effect playlist's name (playlists.h kListNameMax)
// EFFECTS keeps its setup in the fields the other kinds use, so a saved
// button stays the same size: name is the effect (the panel's spelling; the
// longest it offers is 16 letters), league the palette (a WLED palette id),
// sport the speed and id the intensity.
struct RemoteTarget {
  uint8_t kind{0};  // RemoteKind
  uint8_t league{0};             // TEAM, LEAGUE
  uint32_t id{0};                // TEAM
  uint8_t sport{0};              // SPORT, a Sport
  char name[kRemoteNameMax]{};   // LIST, FXLIST, no terminator when full
} __attribute__((packed));

constexpr uint8_t kRemoteFxDefault = 128;  // speed and intensity left out of fx:

// A button that changes Showing, rather than what the panel follows.
inline bool remote_is_page(uint8_t kind) {
  return (kind >= (uint8_t) RemoteKind::SCOREBOARD && kind <= (uint8_t) RemoteKind::EFFECTS) ||
         kind == (uint8_t) RemoteKind::FXLIST;
}

// The effects and palettes this build has, which only the effects package
// knows (pages/effects.yaml sets these at boot; the host tests set their
// own). While they are unset an fx: button is refused.
struct FxNames {
  // The effect as the panel spells it, "" for one it can't run
  std::string (*effect)(const std::string &name){nullptr};
  // A palette's id by name (any case), -1 for none
  int (*palette_id)(const std::string &name){nullptr};
  // A palette id's name, "" past the last
  std::string (*palette_name)(uint8_t id){nullptr};
};
inline FxNames &fx_names() {
  static FxNames n;
  return n;
}

// "" for golf too: a golfer has no sport row to play.
inline const char *remote_sport_key(uint8_t sport) {
  return sport < kSportCount && !leaderboard_sport((Sport) sport) ? kSportKeys[sport] : "";
}

inline std::string remote_name(const RemoteTarget &t) {
  size_t n = 0;
  while (n < kRemoteNameMax && t.name[n] != '\0')
    n++;
  return std::string(t.name, n);
}

// "200" into 200; false for anything but 0 to 255 in digits.
inline bool remote_byte(const std::string &v, uint8_t &out) {
  if (v.empty() || v.size() > 3)
    return false;
  int n = 0;
  for (char c : v) {
    if (c < '0' || c > '9')
      return false;
    n = n * 10 + (c - '0');
  }
  if (n > 255)
    return false;
  out = (uint8_t) n;
  return true;
}

// "Rain,Party,128,200" (after fx:) into an EFFECTS target. Empty fields
// take their defaults.
inline bool remote_fx_parse(const std::string &v, RemoteTarget &t) {
  const FxNames &fx = fx_names();
  if (fx.effect == nullptr || fx.palette_id == nullptr)
    return false;
  std::vector<std::string> parts;
  size_t start = 0;
  while (true) {
    size_t comma = v.find(',', start);
    parts.push_back(v.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
    if (comma == std::string::npos)
      break;
    start = comma + 1;
  }
  if (parts.size() > 4)
    return false;
  parts.resize(4);
  std::string effect = fx.effect(parts[0]);
  if (effect.empty() || effect.size() > kRemoteNameMax)
    return false;
  int palette = parts[1].empty() ? 0 : fx.palette_id(parts[1]);
  if (palette < 0 || palette > 255)
    return false;
  uint8_t speed = kRemoteFxDefault, intensity = kRemoteFxDefault;
  if (!parts[2].empty() && !remote_byte(parts[2], speed))
    return false;
  if (!parts[3].empty() && !remote_byte(parts[3], intensity))
    return false;
  t.kind = (uint8_t) RemoteKind::EFFECTS;
  t.league = (uint8_t) palette;
  t.sport = speed;
  t.id = intensity;
  memcpy(t.name, effect.data(), effect.size());
  return true;
}

// The text above into a target; false for anything else. A playlist or
// effect playlist name is kept as sent, up to kRemoteNameMax bytes; the
// component cleans it as it cleans a playlist's.
inline bool remote_parse(const std::string &v, RemoteTarget &t) {
  t = RemoteTarget{};
  if (v == "fav")
    return true;
  static const struct {
    const char *word;
    RemoteKind kind;
  } kWords[] = {{"all", RemoteKind::ALL},
                {"none", RemoteKind::NONE},
                {"live", RemoteKind::LIVE},
                {"scoreboard", RemoteKind::SCOREBOARD},
                {"clock", RemoteKind::CLOCK},
                {"smartboard", RemoteKind::SMART},
                {"keep", RemoteKind::KEEP}};
  for (const auto &w : kWords)
    if (v == w.word) {
      t.kind = (uint8_t) w.kind;
      return true;
    }
  if (v.compare(0, 5, "team:") == 0) {
    uint8_t league = 0;
    uint32_t id = 0;  // not t.id itself: a packed field can't be bound by reference
    if (!parse_team_ref(v.substr(5), league, id) || !known_team(league, id))
      return false;
    t.kind = (uint8_t) RemoteKind::TEAM;
    t.league = league;
    t.id = id;
    return true;
  }
  if (v.compare(0, 7, "league:") == 0) {
    // Live games in that league: a leaderboard league has none.
    const LeagueInfo *l = league_by_key(v.substr(7).c_str());
    if (l == nullptr || leaderboard_sport(l->sport))
      return false;
    t.kind = (uint8_t) RemoteKind::LEAGUE;
    t.league = (uint8_t) l->league;
    return true;
  }
  if (v.compare(0, 6, "sport:") == 0) {
    // A leaderboard sport's key is "", which a bare "sport:" would match.
    for (uint8_t s = 0; s < kSportCount; s++)
      if (v.size() > 6 && v.substr(6) == remote_sport_key(s)) {
        t.kind = (uint8_t) RemoteKind::SPORT;
        t.sport = s;
        return true;
      }
    return false;
  }
  if (v.compare(0, 5, "list:") == 0 && v.size() > 5) {
    t.kind = (uint8_t) RemoteKind::LIST;
    std::string name = v.substr(5, kRemoteNameMax);
    memcpy(t.name, name.data(), name.size());
    return true;
  }
  if (v.compare(0, 7, "fxlist:") == 0 && v.size() > 7) {
    t.kind = (uint8_t) RemoteKind::FXLIST;
    std::string name = v.substr(7, kRemoteNameMax);
    memcpy(t.name, name.data(), name.size());
    return true;
  }
  if (v.compare(0, 3, "fx:") == 0) {
    if (remote_fx_parse(v.substr(3), t))
      return true;
    t = RemoteTarget{};
  }
  return false;
}

// An EFFECTS button's palette by name, or by id when this build can't name it.
inline std::string remote_fx_palette(const RemoteTarget &t) {
  const FxNames &fx = fx_names();
  std::string name = fx.palette_name != nullptr ? fx.palette_name(t.league) : std::string();
  return name.empty() ? std::to_string((unsigned) t.league) : name;
}

inline std::string remote_text(const RemoteTarget &t) {
  switch ((RemoteKind) t.kind) {
    case RemoteKind::TEAM:
      return std::string("team:") + league_key((League) t.league) + ":" + std::to_string(t.id);
    case RemoteKind::LIST:
      return "list:" + remote_name(t);
    case RemoteKind::SPORT:
      return std::string("sport:") + remote_sport_key(t.sport);
    case RemoteKind::ALL:
      return "all";
    case RemoteKind::NONE:
      return "none";
    case RemoteKind::LIVE:
      return "live";
    case RemoteKind::SCOREBOARD:
      return "scoreboard";
    case RemoteKind::CLOCK:
      return "clock";
    case RemoteKind::SMART:
      return "smartboard";
    case RemoteKind::KEEP:
      return "keep";
    case RemoteKind::EFFECTS:
      return "fx:" + remote_name(t) + "," + remote_fx_palette(t) + "," + std::to_string((unsigned) t.sport) + "," +
             std::to_string((unsigned) (t.id & 0xFF));
    case RemoteKind::LEAGUE:
      return std::string("league:") + league_key((League) t.league);
    case RemoteKind::FXLIST:
      return "fxlist:" + remote_name(t);
    default:
      return "fav";
  }
}

enum class SetKind : uint8_t {
  MODE,      // value, read_mode's
  ROTATE,    // value, minutes
  ROTSEC,    // value, seconds on Switch every's steps (startup.h snap_rotate_seconds)
  FAV_SLOT,  // slot (1-4), team (id 0 clears the slot)
  TZ,        // value, index into kTimezones
  TZ_AUTO,   // on
  DOWN,      // on, football
  PLAY,      // on
  ODDS,      // on
  OPP,       // on
  PANELS,    // value modules wide, mask rows; PanelLayout refuses a shape it can't drive
  BIG,       // value, what a bigger screen shows (panel_shape.h kBigGame, kBigScores)
  SERPENTINE,  // on, two rows with the bottom row upside down (PanelLayout::set_serpentine)
  BOOTADDR,  // on
  LOCKON,    // value, minutes
  RELEASE,   // value, seconds
  COLLIDE,   // on
  FAVS,      // teams, in priority order
  TODAY,     // on
  LIVE,      // mask, 0 = auto
  LIVESP,    // mask: F1, Golf and UFC chips in Live games (live_sports.h)
  GAMES,     // value: 1, 2 or 4 games on one screen (games_feed.h games_at_once)
  GAMES_LOOK,  // value, how two or four games are drawn: a GamesLook (games_feed.h)
  AUTOUPD,   // on
  COUNT,     // on, baseball
  MATCH,     // on, soccer
  BETA,      // on, release builds only
  COUNTDOWN,  // on, the next game's countdown card
  TOP25,      // on, the college Top 25 card (rankings.h)
  CD_NAME,    // text, the custom countdown's name
  CD_DATE,    // ymd, the custom countdown's day (0 clears it)
  GAMELEADERS,  // on, this game's leaders card at halftime and the final (game_leaders.h)
  MSG,       // text, the message card's own entries (message.h); "" clears it
  MSGURL,    // text, the list's address; "" clears it
  MSGEVERY,  // value, minutes between the card's turns, 0 = holds the board between games
  BEST,      // on, Live games picks the best game (best_game.h)
  JUMP,      // on, Favorites jumps to the action (favorites.h)
  BANNER,    // on, Favorites shows a banner when another favorite scores
  FAVTAKE,   // on, Live games locks onto a favorite's game while it is live (favorites.h)
  LEADERS,   // on, the season leaders in the pre-game ticker
  NIGHT,        // on, the night schedule (night.h)
  NIGHT_START,  // value, minutes after midnight
  NIGHT_END,    // value, minutes after midnight
  NIGHT_SCREEN, // on: lit at the night brightness, off: dark
  NIGHT_LEVEL,  // value, 1 to 255
  NICK,         // text, the panel's nickname (kNickMax); "" clears it
  ADDR,         // text, the panel's own address without .local (own_address.h); "" clears it
  REMOTE,       // slot 1-4, text: what a WizMote button does (RemoteTarget, remote_text)
  LISTS,        // text, every playlist (playlists.h parse_lists); "" clears them
  LIST,         // value, the playlist Favorite teams plays, 0 = every favorite
  SPORT,        // value, the sport row Favorite teams plays, 1 + Sport; 0 = none (every favorite)
  TOURNEY,      // value, the tournament row Favorite teams plays (tourney.h), 1 up; 0 = none (every favorite)
  HOOK,         // text, the game events' webhook address (hook.h); "" turns it off
  PREGAME,      // value, minutes before the start for the reminder event, 0 = none
  WAKE,         // on, Game-day wake (wake.h)
  WAKE_LEAD,    // value, minutes before the start, kWakeLeadMin to kWakeLeadMax
  AFTER,        // value, After the game: an After
  HOLIDAYFX,    // on, Holiday effects inside After the game: Effects (fx_theme.h)
  TAKEOVER,     // on, Games take over a picked Flights or Weather page (wake.h, take_over_due)
  NEWS,         // on, the news card between games (news.h)
  TOWN,         // text, the weather card's town (weather.h); "" clears it and turns the card off
  WXON,         // on, the weather card between games
  WXUNIT,       // value, the weather's degrees: kWxUnitAuto, kWxUnitF or kWxUnitC (weather.h)
  WXLINE,       // value, the Weather page's bottom line: a WxHold (weather.h), 0 the facts take turns
  WXLOOK,       // value, the Weather page's look: 0 they take turns, 1 sky, 2 big picture, 3 day ahead, 4 posters (weather.h, kWxLookPicks)
  WXSRC,        // value, whose weather: a WxSrc (weather.h), 0 the usual sources
  WXKEY,        // text, the owner's key for the source picked; "" for none, and nothing with the usual ones
  CLOCK_LOOK,   // value, the Clock page's look: a ClkLook (clock_look.h), 0 digital
  CLOCK_DATE,   // on, Digital's small line with the date and AM or PM (clock_digital.h)
  CLOCK_WX,     // on, the weather beside the date on the Clock page's looks (clock_ink.h)
  LEADERBOARDS, // value, the leaderboard leagues picked, a bit per League; named, the leagues the request sets (leaderboards.h)
  FL_RADIUS,    // value, the Flights page's distance step, 0 to kFlRadiusSteps - 1 (flights.h)
  FL_FACE,      // value, kept and ignored: the window's way (0 any, 1 to 8 for N to NW); the card's plane is the highest now (flights.h pick_card)
  FL_LOOK,      // value, one Flights look alone, or 0 for every look (flights_settings.h fl_looks_of_pick)
  FL_LOOKS,     // mask, the Flights looks that take turns (flights_settings.h fl_looks_from); at least one
  FL_SIDE,      // value, beside the Flights radar: 0 one plane in full, 1 the closest planes
  FL_RARE,      // value, what rare planes do: 0 jump to the card on Flights with a banner, 1 off (flights.h FlRareMode)
  FL_KIND,      // value, which planes are rare: 0 notable ones and military, 1 military only (flights.h FlRareKind)
  FL_EMPTY,     // value, the Flights page with no plane within its distance: 0 looks farther out, 1 the weather, 2 the clock
  FL_ISS,       // on, the Space Station on the Flights page while it passes over (flights_iss.h)
  FL_EVERY,     // value, minutes between the Flights page's reads of adsb.lol, kFlEveryMin to kFlEveryMax (flights.h)
  FL_RX,        // text, the owner's own ADS-B receiver (flights.h receiver_url); "" for none
  FL_KEY,       // text, the owner's adsb.lol key; "" for none
  CARDS,        // mask: the between-games cards named, value: those turned on (cards.h); refused: ids left out
  FIELD,        // on, football's field strip on the board (game_viz.h)
  WINBAR,       // on, the win chance line on the board's situation row (row_text.h)
  SPARK,        // accepted and ignored: the score margin chart is gone, apps from before still send it
  TEAM_UP,      // value, a TeamUp: whether this panel shares the live games with the others here (team_up.h)
  TEAM_WORD,    // text, Team up's team word; "" for none
  TEAM_ASK,     // on, whether an app or a page may offer Team up
  RECORDS,      // value, Team records during games: a RecordsLive (records.h)
  CELEBRATE,    // value, celebrate.h CelebLevel: 0 off, 1 subtle, 2 full
  BIGPLAYS,     // on, the big plays' own shows on Full (celeb_<sport>.h)
  KEEPFAV,      // team: a button-only team (playlists.h) becomes a full favorite
  FX_LISTS,     // text, every effect playlist (fx_playlists.h parse_fx_lists); "" clears them
  FX_LIST,      // value, the effect playlist to play from the top, 0 = stop the one playing
  ROTS,         // text, the owner's rotation (rotation.h rot_parse); "" clears it
  ROT,          // on, the rotation plays
  ROT_GO,       // value, the row of the rotation to put up now, from 1; text, what it shows ("lib:12"), "" when not said
  ROT_HOLD,     // value, the row to keep up until play, as ROT_GO; 0 plays on
  F1_SCENES,    // mask, the F1 page's scenes picked (racing_settings.h f1_scenes_from); at least one
  F1_MOMENTS,   // on, the F1 page's moments (lights out, overtakes, the chequered flag)
  F1_DRIVER,    // text, the driver the F1 page follows, "NOR"; "" for none
  F1_LOOK,      // value, the F1 page's look on a bigger screen in a race: 0 turns, 1 big track, 2 timing tower
  CELEB_NOW,    // team: play its score celebration now (celeb_now.h); league 0 for the panel's own
  GOLF_SCENES,  // mask, the golf page's scenes picked (golf_settings.h golf_scenes_from); at least one
  WALK,         // value, a phone's setup walkthrough opened (1), ended (0) or reached You're all set (2): walk.h
  GOLF_LOOK,    // value, the golf leaderboard's look: 0 the owner hasn't picked, 1 Spotlight, 2 Broadcast (golf_settings.h GolfPageLook)
  GOLF_MOMENTS,  // on, the golf page's moments (aces, eagles, new leaders, the playoff)
  HOMETEAMS,     // value, the home teams setup's Add all offers, 0 to 99, for its Where's home screen: walk.h
  OFFER,         // teams, the home teams Use my location offers, for Where's home's logos; none takes them off
  CATCHUP,       // on, What did I miss: the scores since the owner last looked (catchup.h)
  SCORES,        // on, other games' scores on the ticker after the game's own line (score_strip.h)
  UFC_CARDS,     // value, how much of a fight card the UFC page follows: a UfcCards (ufc_settings.h)
  UFC_FIGHTERS,  // text, the fighters it follows, "4285679:Israel Adesanya,..."; "" for none
  TV_DELAY,      // value, Sync with my TV: seconds the board's game is held back, 0 = off (tv_delay.h)
  TV_SYNC,       // on, My TV just showed it; off cancels
  TV_PICK,       // value, which of the plays it was, -1 for one not here yet
  TV_REJECT,     // Wrong play?: not the one it was set by
#if LEAGUE_NASCAR()
  NASCAR_DRIVER,  // text, the driver NASCAR's board follows, "4480:Chris Buescher"; "" for none
#endif
#if LEAGUE_INDYCAR()
  INDYCAR_DRIVER,  // and IndyCar's
#endif
#if LEAGUE_PFL()
  PFL_CARDS,  // value, UFC_CARDS for PFL's fight cards, which start off
#endif
};

struct TeamRef {
  uint8_t league{0};
  uint32_t id{0};
  bool operator==(const TeamRef &o) const { return league == o.league && id == o.id; }
};

struct SetOp {
  SetKind kind{SetKind::MODE};
  int value{0};
  bool on{false};
  uint8_t slot{0};
  LeagueMask mask{0};  // LIVE: a bit per League; other kinds keep their own few bits here
  uint32_t named{0};   // LEADERBOARDS
  TeamRef team;
  std::vector<TeamRef> teams;
  // FAVS: each team's athlete name (fav_names.h), "" for none. Parallel to
  // teams and kept as it is, a plain vector made and freed with the request.
  std::vector<std::string> names;
  std::vector<std::string> refused;  // favs entries left out, for the log
  std::string text;
  uint32_t ymd{0};
};

// A whole number, the whole value: an optional minus and up to six digits.
// "abc", "", "5x" and "1.5" are refused rather than read as 0 or 5.
inline bool parse_whole_int(const std::string &v, int &out) {
  size_t i = !v.empty() && v[0] == '-' ? 1 : 0;
  if (v.size() == i || v.size() - i > 6)
    return false;
  int n = 0;
  for (size_t k = i; k < v.size(); k++) {
    if (v[k] < '0' || v[k] > '9')
      return false;
    n = n * 10 + (v[k] - '0');
  }
  out = i ? -n : n;
  return true;
}

// Decodes one key=value from the request. False when the key is unknown or
// the value is refused: the firmware logs it and changes nothing. Switches
// are on for "1" only. The mode, panel count, night level and the minute and
// second settings take a whole number only (parse_whole_int); the other
// numbers read like atoi.
inline bool parse_set(const std::string &k, const std::string &v, SetOp &op, size_t fav_max) {
  op = SetOp{};
  auto on = [&](SetKind kind) {
    op.kind = kind;
    op.on = v == "1";
    return true;
  };
  if (k == "mode") {
    op.kind = SetKind::MODE;
    if (!parse_whole_int(v, op.value))
      return false;
    op.value = read_mode(op.value);
    return op.value >= 0;
  }
  if (k == "rotate") {
    op.kind = SetKind::ROTATE;
    if (!parse_whole_int(v, op.value))
      return false;
    op.value = clamp_rotate_minutes(op.value);
    return true;
  }
  if (k == "rotsec") {
    op.kind = SetKind::ROTSEC;
    if (!parse_whole_int(v, op.value))
      return false;
    op.value = snap_rotate_seconds(op.value);
    return true;
  }
  if (k == "lockon") {
    op.kind = SetKind::LOCKON;
    if (!parse_whole_int(v, op.value))
      return false;
    op.value = clamp_lockon_minutes(op.value);
    return true;
  }
  if (k == "release") {
    op.kind = SetKind::RELEASE;
    if (!parse_whole_int(v, op.value))
      return false;
    op.value = clamp_release_seconds(op.value);
    return true;
  }
  if (k == "panels") {
    // "2" is two modules wide in one row; "2x2" is wide by rows. 1 and up;
    // the panel layout refuses a shape it doesn't drive.
    op.kind = SetKind::PANELS;
    int rows = 1;
    const size_t x = v.find('x');
    if (x != std::string::npos && (!parse_whole_int(v.substr(x + 1), rows) || rows < 1 || rows > 255))
      return false;
    op.mask = (uint16_t) rows;
    return parse_whole_int(v.substr(0, x), op.value) && op.value >= 1 && op.value <= 255;
  }
  if (k == "big") {
    // "game" or "scores"; a choice this firmware doesn't have is refused.
    op.kind = SetKind::BIG;
    op.value = panel_shape::big_parse(v.c_str());
    return op.value >= 0;
  }
  if (k == "tz") {
    op.kind = SetKind::TZ;
    op.value = timezone_index(v.c_str());
    return op.value >= 0;
  }
  if (k == "live") {
    op.kind = SetKind::LIVE;
    op.mask = live_mask_from_keys(v);
    return true;
  }
  if (k == "livesp") {
    op.kind = SetKind::LIVESP;
    op.mask = live_sports_from_keys(v);
    return true;
  }
  if (k == "games") {
    op.kind = SetKind::GAMES;
    return parse_whole_int(v, op.value) && (op.value == 1 || op.value == 2 || op.value == 4);
  }
  if (k == "gameslook") {
    op.kind = SetKind::GAMES_LOOK;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kGamesLooks;
  }
  if (k == "favs") {
    // "mlb:15,nfl:6,..." in priority order; "" clears the list. Unknown teams
    // and repeats drop out; the rest keep their order up to fav_max. An
    // athlete may carry a name after the id, "pga:9478:Scottie Scheffler".
    op.kind = SetKind::FAVS;
    size_t start = 0;
    while (start < v.size() && op.teams.size() < fav_max) {
      size_t comma = v.find(',', start);
      std::string ref = v.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
      start = comma == std::string::npos ? v.size() : comma + 1;
      TeamRef t;
      if (!parse_team_ref(ref, t.league, t.id) || !known_team(t.league, t.id)) {
        op.refused.push_back(ref);
        continue;
      }
      bool dup = false;
      for (const auto &f : op.teams)
        dup = dup || f == t;
      if (!dup) {
        op.teams.push_back(t);
        op.names.push_back(athlete_league(t.league) ? fav_ref_name(ref) : std::string());
      }
    }
    return true;
  }
  if (k.size() == 4 && k.compare(0, 3, "fav") == 0 && k[3] >= '1' && k[3] <= '4') {
    // One of the remote's four slots; "none" or "" clears it.
    op.kind = SetKind::FAV_SLOT;
    op.slot = (uint8_t) (k[3] - '0');
    if (parse_team_ref(v, op.team.league, op.team.id) && known_team(op.team.league, op.team.id))
      return true;
    op.team = TeamRef{};
    return v == "none" || v.empty();
  }
  if (k == "keepfav") {
    // A team a remote button added (a button-only team), kept as a full
    // favorite. Any other team does nothing where the favorites are known.
    op.kind = SetKind::KEEPFAV;
    return parse_team_ref(v, op.team.league, op.team.id) && known_team(op.team.league, op.team.id);
  }
  if (k == "celebnow") {
    // A team's score celebration, played once now, or "panel" for the
    // panel's own (celeb_now.h). Whether the panel plays it is handle_set_'s.
    op.kind = SetKind::CELEB_NOW;
    if (v == "panel")
      return true;
    return parse_team_ref(v, op.team.league, op.team.id) && known_team(op.team.league, op.team.id);
  }
  if (k == "walk") {
    // 1 when a phone's setup walkthrough opens, 0 when it ends, 2 for You're
    // all set (the payoff, then the screen goes by itself). Only those, so a
    // typo can't leave the setup screen up.
    op.kind = SetKind::WALK;
    op.on = v == "1" || v == "2";
    op.value = v == "2" ? 2 : op.on ? 1 : 0;
    return v == "1" || v == "0" || v == "2";
  }
  if (k == "msg") {
    op.kind = SetKind::MSG;
    op.text = message_clean(v, kMsgTextMax, true);
    return true;
  }
  if (k == "nick") {
    op.kind = SetKind::NICK;
    op.text = message_clean(utf8_only(v), kNickMax, false);
    return true;
  }
  if (k == "addr") {
    op.kind = SetKind::ADDR;
    op.text = addr_clean(v);
    return op.text.empty() || addr_ok(op.text);
  }
  if (k == "msgurl") {
    op.kind = SetKind::MSGURL;
    op.text = v;
    return msg_url_ok(v);
  }
  if (k == "msgevery") {
    // 0 means something here, so text isn't read as 0 like the other numbers.
    op.kind = SetKind::MSGEVERY;
    op.value = clamp_msg_every(atoi(v.c_str()));
    return !v.empty() && v[0] >= '0' && v[0] <= '9';
  }
  if (k == "nightstart" || k == "nightend") {
    // "23:00", the form a time field sends; anything else is refused.
    op.kind = k == "nightstart" ? SetKind::NIGHT_START : SetKind::NIGHT_END;
    op.value = night_parse_time(v);
    return op.value >= 0;
  }
  if (k == "celebrate") {
    // 0 off, 1 subtle, 2 full; anything else is refused.
    op.kind = SetKind::CELEBRATE;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value <= 2;
  }
  if (k == "offer") {
    // The home teams a phone's Use my location found, offered on the setup
    // screen's Where's home before any is added: "nfl:6,nba:6,...", ""
    // takes the offer off. Unknown teams and repeats drop out, the rest keep
    // their order up to fav_max, as favs does.
    op.kind = SetKind::OFFER;
    size_t start = 0;
    while (start < v.size() && op.teams.size() < fav_max) {
      size_t comma = v.find(',', start);
      std::string ref = v.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
      start = comma == std::string::npos ? v.size() : comma + 1;
      TeamRef t;
      if (!parse_team_ref(ref, t.league, t.id) || !known_team(t.league, t.id)) {
        op.refused.push_back(ref);
        continue;
      }
      bool dup = false;
      for (const auto &o : op.teams)
        dup = dup || o == t;
      if (!dup)
        op.teams.push_back(t);
    }
    return true;
  }
  if (k == "hometeams") {
    // The home teams near the town setup's Where's home just found, as many
    // as its Add all offers: the panel's setup screen says the number. A
    // whole number 0 to 99; anything else is refused.
    op.kind = SetKind::HOMETEAMS;
    int n = -1;
    if (!parse_whole_int(v, n) || n < 0 || n > 99)
      return false;
    op.value = n;
    return true;
  }
  if (k == "nightlevel") {
    // A whole number, held to 1..255; text is refused.
    op.kind = SetKind::NIGHT_LEVEL;
    int level = 0;
    if (!parse_whole_int(v, level))
      return false;
    op.value = level < 1 ? 1 : level > 255 ? 255 : level;
    return true;
  }
  if (k == "lists") {
    // Parsed by playlists.h once the request's favorites are in, since a
    // playlist can only hold favorites.
    op.kind = SetKind::LISTS;
    op.text = v;
    return true;
  }
  if (k == "list") {
    // 0 means something here, so text isn't read as 0 like the other numbers.
    // A number past the last playlist is refused where the playlists are known.
    // strtol, not atoi: a number too long for an int saturates, and is refused.
    op.kind = SetKind::LIST;
    long n = strtol(v.c_str(), nullptr, 10);
    op.value = n >= 0 && n <= 16 ? (int) n : -1;
    return !v.empty() && v[0] >= '0' && v[0] <= '9' && op.value >= 0;
  }
  if (k == "fxlists") {
    // Parsed where the panel's effects and palettes are known (fx_playlists.h).
    op.kind = SetKind::FX_LISTS;
    op.text = v;
    return true;
  }
  if (k == "rots") {
    // Rows this firmware can't show are left out where it is saved.
    op.kind = SetKind::ROTS;
    op.text = v;
    return true;
  }
  if (k == "rot")
    return on(SetKind::ROT);
  if (k == "rothold" && v == "0") {
    op.kind = SetKind::ROT_HOLD;
    op.value = 0;
    return true;
  }
  if (k == "rotgo" || k == "rothold") {
    // "2" or "2:lib:12": a row's place, 1 to 16 (rotation.h kRotRows), and
    // what it shows, so rows moved since still find it. One that isn't there,
    // or with the rotation off, does nothing where the rows are known.
    op.kind = k == "rotgo" ? SetKind::ROT_GO : SetKind::ROT_HOLD;
    const size_t colon = v.find(':');
    op.text = colon == std::string::npos ? "" : v.substr(colon + 1);
    return parse_whole_int(v.substr(0, colon), op.value) && op.value >= 1 && op.value <= 16;
  }
  if (k == "f1scenes") {
    // "track,battle": the scene words in any order, at least one
    op.kind = SetKind::F1_SCENES;
    op.mask = f1_scenes_from(v.c_str());
    return op.mask != 0;
  }
  if (k == "golfmoments")
    return on(SetKind::GOLF_MOMENTS);
  if (k == "f1moments")
    return on(SetKind::F1_MOMENTS);
  if (k == "f1look") {
    op.kind = SetKind::F1_LOOK;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kF1LookPicks;
  }
  if (k == "golfscenes") {
    // "golfer,board": the scene words in any order, at least one
    op.kind = SetKind::GOLF_SCENES;
    op.mask = golf_scenes_from(v.c_str());
    return op.mask != 0;
  }
  if (k == "golflook") {
    op.kind = SetKind::GOLF_LOOK;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kGolfLookPicks;
  }
  if (k == "ufccards") {
    // "main", "maincard", "all" or "off"; a choice this firmware doesn't have is refused.
    op.kind = SetKind::UFC_CARDS;
    op.value = ufc_cards_from(v);
    return op.value >= 0;
  }
  if (k == "ufcfighters") {
    op.kind = SetKind::UFC_FIGHTERS;
    op.text = v;
    UfcFollow f{};
    return ufc_fighters_from(v, f);
  }
#if LEAGUE_NASCAR()
  if (k == "nascardriver") {
    op.kind = SetKind::NASCAR_DRIVER;
    op.text = v;
    BoardDriver d;
    return board_driver_from(v, d);
  }
#endif
#if LEAGUE_INDYCAR()
  if (k == "indycardriver") {
    op.kind = SetKind::INDYCAR_DRIVER;
    op.text = v;
    BoardDriver d;
    return board_driver_from(v, d);
  }
#endif
#if LEAGUE_PFL()
  if (k == "pflcards") {
    op.kind = SetKind::PFL_CARDS;
    op.value = ufc_cards_from(v);
    return op.value >= 0;
  }
#endif
  if (k == "f1driver") {
    // The driver's code, "nor" read as "NOR"; "" for none
    op.kind = SetKind::F1_DRIVER;
    op.text = v;
    for (char &c : op.text)
      if (c >= 'a' && c <= 'z')
        c = (char) (c - 'a' + 'A');
    return f1_code_ok(op.text.c_str());
  }
  if (k == "fxlist") {
    // 0 to 4 (fx_playlists.h kFxListMax), a whole number; one past the last
    // playlist is refused where the playlists are known.
    op.kind = SetKind::FX_LIST;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value <= 4;
  }
  if (k == "sport") {
    // A sport row (playlists.h) by its kSportKeys word; "none" stops the one
    // playing. A sport with no row is refused where the favorites are known.
    op.kind = SetKind::SPORT;
    op.value = v == "none" ? 0 : sport_row_from_key(v.c_str());
    return v == "none" || op.value != 0;
  }
  if (k == "tourney") {
    // A tournament row (tourney.h) by its key; "none" stops the one playing.
    // A row that isn't offered now is refused where the date is known.
    op.kind = SetKind::TOURNEY;
    op.value = v == "none" ? 0 : tourney_by_key(v.c_str());
    return v == "none" || op.value != 0;
  }
  if (k.size() == 7 && k.compare(0, 6, "remote") == 0 && k[6] >= '1' && k[6] <= '4') {
    RemoteTarget t;
    if (!remote_parse(v, t))
      return false;
    op.kind = SetKind::REMOTE;
    op.slot = (uint8_t) (k[6] - '0');
    op.text = remote_text(t);
    return true;
  }
  if (k == "hook") {
    op.kind = SetKind::HOOK;
    op.text = v;
    return hook_url_ok(v);
  }
  if (k == "pregame") {
    op.kind = SetKind::PREGAME;
    if (!parse_whole_int(v, op.value))
      return false;
    op.value = clamp_pregame_minutes(op.value);
    return true;
  }
  if (k == "wakelead") {
    op.kind = SetKind::WAKE_LEAD;
    if (!parse_whole_int(v, op.value))
      return false;
    op.value = clamp_wake_lead(op.value);
    return true;
  }
  if (k == "tv_delay") {
    op.kind = SetKind::TV_DELAY;
    if (!parse_whole_int(v, op.value))
      return false;
    op.value = clamp_tv_delay(op.value);
    return true;
  }
  if (k == "tv_sync") {
    op.kind = SetKind::TV_SYNC;
    op.on = v == "1";
    return op.on || v == "0";
  }
  if (k == "tv_pick") {
    op.kind = SetKind::TV_PICK;
    return parse_whole_int(v, op.value) && op.value >= -1 && op.value < kTvPickMax;
  }
  if (k == "tv_reject") {
    op.kind = SetKind::TV_REJECT;
    return v == "1";
  }
  if (k == "teamup") {
    // "off", "split" or "same"; a choice this firmware doesn't have is refused.
    op.kind = SetKind::TEAM_UP;
    op.value = team_up_parse(v);
    return op.value >= 0;
  }
  if (k == "teamask") {
    // 0 the owner answered the offer, 1 offer it again.
    op.kind = SetKind::TEAM_ASK;
    op.on = v == "1";
    return v == "0" || v == "1";
  }
  if (k == "teamword") {
    op.kind = SetKind::TEAM_WORD;
    op.text = v;
    return team_word_ok(v);
  }
  if (k == "records") {
    // "breaks", "always" or "never"; a choice this firmware doesn't have is refused.
    op.kind = SetKind::RECORDS;
    op.value = records_live_parse(v);
    return op.value >= 0;
  }
  if (k == "after") {
    // "off", "clock" or "scoreboard"; a choice this firmware doesn't have is refused.
    op.kind = SetKind::AFTER;
    op.value = after_parse(v);
    return op.value >= 0;
  }
  if (k == "wake")
    return on(SetKind::WAKE);
  if (k == "holidayfx")
    return on(SetKind::HOLIDAYFX);
  if (k == "takeover")
    return on(SetKind::TAKEOVER);
  if (k == "town") {
    op.kind = SetKind::TOWN;
    op.text = town_clean(v);
    return true;
  }
  if (k == "wxon")
    return on(SetKind::WXON);
  if (k == "leaderboards") {
    // "golf:pga,lpga" sets golf's tours and leaves any other sport as it is;
    // a sport or league this firmware doesn't have is skipped (refused, for
    // the log). Refused when it names no sport the panel has.
    op.kind = SetKind::LEADERBOARDS;
    LeaderboardsText t;
    bool ok = parse_leaderboards(v, t);
    op.value = (int) t.on;
    op.named = t.named;
    op.refused = std::move(t.skipped);
    return ok;
  }
  if (k == "wxunit") {
    // 0 auto (the town's country, else the time zone), 1 F, 2 C
    op.kind = SetKind::WXUNIT;
    op.value = v == "0" ? kWxUnitAuto : v == "1" ? kWxUnitF : v == "2" ? kWxUnitC : -1;
    return op.value >= 0;
  }
  if (k == "wxline") {
    op.kind = SetKind::WXLINE;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kWxHolds;
  }
  if (k == "wxlook") {
    op.kind = SetKind::WXLOOK;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kWxLookPicks;
  }
  if (k == "wxsrc") {
    op.kind = SetKind::WXSRC;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kWxSrcs;
  }
  if (k == "wxkey") {
    op.kind = SetKind::WXKEY;
    op.text = v;
    return fl_text_ok(v);
  }
  if (k == "clklook") {
    op.kind = SetKind::CLOCK_LOOK;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kClkLooks;
  }
  if (k == "clkdate")
    return on(SetKind::CLOCK_DATE);
  if (k == "clkwx")
    return on(SetKind::CLOCK_WX);
  if (k == "flrad") {
    op.kind = SetKind::FL_RADIUS;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kFlRadiusSteps;
  }
  if (k == "flface") {
    op.kind = SetKind::FL_FACE;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value <= 8;
  }
  if (k == "fllook") {
    op.kind = SetKind::FL_LOOK;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kFlLookPicks;
  }
  if (k == "fllooks") {
    // "night,radar": the look words in any order, at least one
    op.kind = SetKind::FL_LOOKS;
    op.mask = fl_looks_from(v.c_str());
    return op.mask != 0;
  }
  if (k == "flside") {
    op.kind = SetKind::FL_SIDE;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kFlSides;
  }
  if (k == "flrare") {
    op.kind = SetKind::FL_RARE;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kFlRareModes;
  }
  if (k == "flkind") {
    op.kind = SetKind::FL_KIND;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kFlRareKinds;
  }
  if (k == "flempty") {
    op.kind = SetKind::FL_EMPTY;
    return parse_whole_int(v, op.value) && op.value >= 0 && op.value < (int) kFlEmptyPicks;
  }
  if (k == "fliss")
    return on(SetKind::FL_ISS);
  if (k == "flevery") {
    op.kind = SetKind::FL_EVERY;
    return parse_whole_int(v, op.value) && op.value >= (int) kFlEveryMin && op.value <= (int) kFlEveryMax;
  }
  if (k == "flrx" || k == "flkey") {
    op.kind = k == "flrx" ? SetKind::FL_RX : SetKind::FL_KEY;
    op.text = v;
    return fl_text_ok(v);
  }
  if (k == "night")
    return on(SetKind::NIGHT);
  if (k == "nightscreen")
    return on(SetKind::NIGHT_SCREEN);
  if (k == "tzauto")
    return on(SetKind::TZ_AUTO);
  if (k == "down")
    return on(SetKind::DOWN);
  if (k == "field")
    return on(SetKind::FIELD);
  if (k == "winbar")
    return on(SetKind::WINBAR);
  if (k == "spark")
    return on(SetKind::SPARK);
  if (k == "count")
    return on(SetKind::COUNT);
  if (k == "match")
    return on(SetKind::MATCH);
  if (k == "play")
    return on(SetKind::PLAY);
  if (k == "odds")
    return on(SetKind::ODDS);
  if (k == "opp")
    return on(SetKind::OPP);
  if (k == "bigplays")
    return on(SetKind::BIGPLAYS);
  if (k == "bootaddr")
    return on(SetKind::BOOTADDR);
  if (k == "collide")
    return on(SetKind::COLLIDE);
  if (k == "today")
    return on(SetKind::TODAY);
  if (k == "autoupd")
    return on(SetKind::AUTOUPD);
  if (k == "beta")
    return on(SetKind::BETA);
  if (k == "countdown")
    return on(SetKind::COUNTDOWN);
  if (k == "top25")
    return on(SetKind::TOP25);
  if (k == "news")
    return on(SetKind::NEWS);
  if (k == "cards") {
    op.kind = SetKind::CARDS;
    uint16_t named = 0, cards_on = 0;
    if (!parse_cards(v, named, cards_on, op.refused))
      return false;
    op.mask = named;
    op.value = cards_on;
    return true;
  }
  if (k == "cdname") {
    op.kind = SetKind::CD_NAME;
    op.text = countdown_name(v);
    return true;
  }
  if (k == "cddate") {
    // "2026-12-25"; "" or "none" clears it. Anything else is refused.
    op.kind = SetKind::CD_DATE;
    return parse_countdown_date(v, op.ymd);
  }
  if (k == "gameleaders")
    return on(SetKind::GAMELEADERS);
  if (k == "best")
    return on(SetKind::BEST);
  if (k == "jump")
    return on(SetKind::JUMP);
  if (k == "banner")
    return on(SetKind::BANNER);
  if (k == "favtake")
    return on(SetKind::FAVTAKE);
  if (k == "leaders")
    return on(SetKind::LEADERS);
  if (k == "serpentine")
    return on(SetKind::SERPENTINE);
  if (k == "catchup")
    return on(SetKind::CATCHUP);
  if (k == "scores")
    return on(SetKind::SCORES);
  return false;
}

// One request's keys, in kSetKeys order: parse_set, and a weather key whose
// own source is refused goes with it. It would be saved for, and sent to, the
// source picked before.
struct SetRequest {
  bool take(const std::string &k, const std::string &v, SetOp &op, size_t fav_max) {
    if (this->no_src_ && k == "wxkey")
      return false;
    const bool ok = parse_set(k, v, op, fav_max);
    if (!ok && k == "wxsrc")
      this->no_src_ = true;
    return ok;
  }

 protected:
  bool no_src_{false};
};

}  // namespace espn
