// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The settings backup: GET /gameday/settings writes the panel's settings as
// one JSON document and POST /gameday/settings takes one back, for the device
// page's Export and Import and the apps' back up and restore. The document's
// keys are POST /gameday/set's, with JSON types instead of text:
//   {"schema": 1, "version": "v2026.10.1", "name": "gameday-2f6a70",
//    "mode": 4, "favs": ["nfl:6", "", "mlb:15"],
//    "live": [], "tz": "US Central", "down": true, ..., "brightness": 128}
// "" in favs is an empty slot (the remote's buttons keep their
// teams), [] in live the leagues of the teams it follows. lists are the
// playlists by name and team, [{"n": "Football", "t": ["nfl:6", "ncaa:251"]}], each with
// its options when set: "days" ("06", 0 Sunday to 6 Saturday), "start" and
// "end" ("11:00"), "only" and "today" (playlists.h ListOpt), "color" and
// "icon" ("blue", "star": playlists.h kListColors, kListIcons); cards the
// between-games cards by id, {"next": true, "clock": false} (cards.h); remote1 to
// remote4 what the WizMote's buttons do (set_request.h RemoteTarget); fxlists the
// effect playlists, [{"n": "Party", "shuffle": true, "fx": [{"e": "Matrix", "p": "Party",
// "s": 128, "i": 128, "w": 15}]}] (fx_playlists.h; w is seconds). brightness and
// speed are the Home Assistant numbers Brightness and Scroll Speed (speed 1 to
// 20, scroll_speed.h). Firmware before the 1 to 20 scale wrote "scroll", 1 to
// 10; a restore leaves that out, since a step on the old scale isn't one on
// this.
//
// An import is checked whole before anything changes: a value of the wrong
// type, or text the panel can't read (a team, a time, an address), refuses
// the document. What this firmware doesn't know or can't take (a key, a team,
// a league, a time zone or a page's scene from newer firmware, a number out of
// its range, a favorite past its 16, a UFC choice or fighter, a message list
// address it can't read) is left out and listed, so a backup still restores
// across versions. The nickname, the panel's own address and
// the panel layout describe the panel, not the owner's choices: they come
// back only onto the panel the file was saved from (its "name", the hostname,
// which a factory reset keeps), and a file from another panel lists them as
// kept. Wi-Fi networks and the WizMote pairing are not in it.
// Pure, no ESPHome includes, so the host tests cover it.
#pragma once

#include <ArduinoJson.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "../panel_layout/panel_shape.h"
#include "auto_update.h"
#include "espn_parse.h"
#include "fx_playlists.h"
#include "league_switches.h"
#include "playlists.h"
#include "rotation.h"
#include "scroll_speed.h"
#include "set_request.h"

namespace espn {

// Goes up only when a key changes meaning; new keys don't need it, since an
// older firmware lists what it doesn't know and restores the rest.
constexpr int kSettingsSchema = 1;
// The largest import the panel reads. A typical document is about 1 KB; one
// with every favorite in all 16 playlists is about 6 KB, four full effect
// playlists add about 3 KB, and 16 followed golfers with names at their cap
// add about 1.5 KB. Each playlist can name every league, so a league switched
// on adds up to about 200 bytes. test_settings.cpp checks the fullest export
// fits. The buffer is PSRAM, held only during an import.
constexpr size_t kSettingsMaxBytes = 20480;

enum class SettingType : uint8_t { NONE, BOOL, INT, TEXT, LIST, PLAYLISTS, CARDS, FX_PLAYLISTS };

// The JSON type of each set key in a settings document.
inline SettingType setting_type(const char *k) {
  static const char *const kBool[] = {"tzauto", "down",   "play",  "odds",  "opp",    "bootaddr",   "today",
                                      "autoupd", "count", "match", "beta",  "best",   "jump",       "banner",
                                      "leaders", "night", "nightscreen", "favtake", "countdown", "top25",
                                      "news",    "gameleaders", "wxon", "wake", "holidayfx", "takeover",
                                      "field",   "winbar", "spark", "bigplays", "f1moments", "golfmoments", "scores", "catchup",
                                      "serpentine", "fliss", "clkdate", "clkwx"};
  static const char *const kInt[] = {"mode",  "rotate",   "rotsec",   "panels",    "lockon",
                                     "release", "collide", "msgevery", "nightlevel", "list", "pregame",
                                     "wakelead", "celebrate", "wxunit", "wxline", "wxlook", "wxsrc", "clklook", "flrad", "flface", "fllook", "flside", "flrare", "flkind", "flempty", "flevery", "f1look", "golflook", "games", "gameslook", "tv_delay"};
  static const char *const kText[] = {"fav1", "fav2", "fav3",       "fav4",     "tz",   "msg",
                                      "msgurl", "nightstart", "nightend", "nick", "addr", "cdname", "cddate", "hook",
                                      "sport", "livesp", "town", "after", "records", "teamup", "remote1", "remote2", "remote3", "remote4", "flrx",
                                      "f1scenes", "f1driver", "golfscenes", "fllooks", "leaderboards", "big", "ufccards", "ufcfighters", "rots",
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
  static const char *const kList[] = {"favs", "live"};
  for (const char *b : kBool)
    if (strcmp(k, b) == 0)
      return SettingType::BOOL;
  for (const char *i : kInt)
    if (strcmp(k, i) == 0)
      return SettingType::INT;
  for (const char *t : kText)
    if (strcmp(k, t) == 0)
      return SettingType::TEXT;
  for (const char *l : kList)
    if (strcmp(k, l) == 0)
      return SettingType::LIST;
  if (strcmp(k, "lists") == 0)
    return SettingType::PLAYLISTS;
  if (strcmp(k, "cards") == 0)
    return SettingType::CARDS;
  if (strcmp(k, "fxlists") == 0)
    return SettingType::FX_PLAYLISTS;
  return SettingType::NONE;
}

// "nfl:6", or "" for no team or one this firmware doesn't know.
inline std::string team_ref_text(JsonObjectConst t) {
  const char *l = t["l"] | "";
  uint32_t id = t["id"] | 0u;
  if (*l == '\0' || id == 0)
    return "";
  return std::string(l) + ":" + std::to_string(id);
}

// A favorite as the backup's favs list writes it: the ref, and an athlete's
// kept name after it, "pga:9478:Scottie Scheffler" (fav_names.h). Strings
// as the whole export builds (team_ref_text), only when a backup is taken or
// checked.
inline std::string fav_ref_text(JsonObjectConst t) {
  std::string ref = team_ref_text(t);
  const LeagueInfo *info = league_by_key(t["l"] | "");
  std::string name = athlete_name_clean(t["name"] | "");
  if (ref.empty() || info == nullptr || !athlete_league((uint8_t) info->league) || name.empty())
    return ref;
  return ref + ":" + name;
}

// The settings document from the state document (GET /gameday/state), which
// the panel keeps built on its main loop, so the web server never reads a
// setting while the loop changes it. live_mask is Live games' own list (0 for
// automatic): the state's live list is what the panel scans now, every league
// while no favorite is picked. brightness and scroll (Scroll Speed) are -1 in a build without
// those numbers. Keys the state leaves out (autoupd and beta in some builds)
// are left out here too. sched is sched_backup's number: during a schedule's
// hours the state's mode and playlist are the schedule's, and a restore would
// make them the owner's.
inline void settings_from_state(JsonObjectConst s, LeagueMask live_mask, int brightness, int scroll, JsonDocument &out,
                                uint32_t sched = 0) {
  out.clear();
  out["schema"] = kSettingsSchema;
  if (s["version"].is<const char *>())
    out["version"] = s["version"];
  if (s["name"].is<const char *>())
    out["name"] = s["name"];
  // In the device page's order. Ints, switches and text have the state's
  // key and type; the rest are converted.
  static const char *const kKeys[] = {"nick",     "addr",     "mode",     "favs",     "rotate",      "rotsec",     "lockon",     "release",
                                      "tv_delay", "collide",  "today",    "jump",     "banner",      "favtake",    "live",       "livesp",     "games", "gameslook",
                                      "tz",       "tzauto",   "down",     "count",       "match",      "play",
                                      "odds",     "leaders",  "scores",   "catchup",  "field",    "winbar",      "spark",      "records",    "teamup",   "opp",      "celebrate",   "bigplays",    "best",        "bootaddr",   "night",
                                      "nightstart", "nightend", "nightscreen", "nightlevel", "wake", "wakelead",
                                      "after",    "holidayfx",    "takeover", "cards",    "countdown",
                                      "top25",    "leaderboards", "news",     "cdname",   "cddate",   "town",        "wxon",     "wxunit",   "wxline",   "wxlook",   "wxsrc",    "clklook",  "clkdate",  "clkwx",    "flrad",    "flface",   "fllook",   "fllooks",  "flside",   "flrare",   "flkind",   "flempty",  "fliss",    "flevery",  "flrx",     "f1scenes", "f1moments", "f1driver", "f1look", "golfscenes", "golflook", "golfmoments", "ufccards", "ufcfighters", "gameleaders",
                                      "msg",      "msgurl",   "msgevery", "autoupd",     "beta",
                                      "lists",    "list",     "sport",    "hook",       "pregame",  "remote1",  "remote2",  "remote3",  "remote4",
                                      "fxlists",  "rots",     "big",      "serpentine",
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
  for (const char *k : kKeys) {
    if (strcmp(k, "favs") == 0) {
      // An empty slot is "", kept so the teams after it keep their buttons;
      // the empty slots at the end are left off. A button-only team (btn)
      // is left out too: its remote button's team brings it back as one.
      if (!s["favs"].is<JsonArrayConst>())
        continue;
      std::vector<std::string> favs;
      for (JsonVariantConst f : s["favs"].as<JsonArrayConst>())
        favs.push_back(f.is<JsonObjectConst>() && !(f["btn"] | false) ? fav_ref_text(f) : std::string());
      while (!favs.empty() && favs.back().empty())
        favs.pop_back();
      JsonArray list = out["favs"].to<JsonArray>();
      for (const auto &f : favs)
        list.add(f);
    } else if (strcmp(k, "lists") == 0) {
      // The state's teams are places in favs; the backup names them.
      if (!s["lists"].is<JsonArrayConst>())
        continue;
      JsonArrayConst favs = s["favs"].as<JsonArrayConst>();
      JsonArray lists = out["lists"].to<JsonArray>();
      for (JsonObjectConst l : s["lists"].as<JsonArrayConst>()) {
        JsonObject o = lists.add<JsonObject>();
        o["n"] = l["n"];
        JsonArray t = o["t"].to<JsonArray>();
        for (JsonVariantConst f : l["f"].as<JsonArrayConst>()) {
          std::string ref = f.is<int>() ? team_ref_text(favs[f.as<int>()].as<JsonObjectConst>()) : std::string();
          if (!ref.empty())
            t.add(ref);
        }
        // Its options (playlists.h ListOpt), only what is set, so a backup
        // from firmware without them reads the same.
        const char *days = l["days"] | "";
        if (*days != '\0') {
          o["days"] = days;
          const char *start = l["start"] | "00:00", *end = l["end"] | "00:00";
          if (strcmp(start, end) != 0) {
            o["start"] = start;
            o["end"] = end;
          }
        }
        if (l["only"] | false)
          o["only"] = true;
        if (l["today"].is<bool>())
          o["today"] = l["today"].as<bool>();
        // Its color and icon, also only when set.
        for (const char *key : {"color", "icon"}) {
          const char *v = l[key] | "";
          if (*v != '\0')
            o[key] = v;
        }
        // Its sports by league key, [] for none, so a restore sets them
        // rather than keeping what the panel has (state from firmware
        // before sports has none to write).
        if (l["lg"].is<JsonArrayConst>()) {
          JsonArray lg = o["lg"].to<JsonArray>();
          for (JsonVariantConst k : l["lg"].as<JsonArrayConst>())
            if (k.is<const char *>())
              lg.add(k.as<const char *>());
        }
      }
    } else if (strcmp(k, "fxlists") == 0) {
      // Effect playlists as the state has them (fx_playlists.h), Shuffle
      // only when on. Which one plays now isn't kept, as Showing isn't.
      if (!s["fxlists"].is<JsonArrayConst>())
        continue;
      JsonArray lists = out["fxlists"].to<JsonArray>();
      for (JsonObjectConst l : s["fxlists"].as<JsonArrayConst>()) {
        JsonObject o = lists.add<JsonObject>();
        o["n"] = l["n"];
        if (l["shuffle"] | false)
          o["shuffle"] = true;
        JsonArray fx = o["fx"].to<JsonArray>();
        for (JsonObjectConst e : l["fx"].as<JsonArrayConst>()) {
          JsonObject x = fx.add<JsonObject>();
          for (const char *key : {"e", "p", "s", "i", "w"})
            x[key] = e[key];
        }
      }
    } else if (strcmp(k, "cards") == 0) {
      // The state's list, as {"next": true, ...}: an object, so a backup
      // from older firmware leaves a newer card at its default.
      if (!s["cards"].is<JsonArrayConst>())
        continue;
      JsonObject cards = out["cards"].to<JsonObject>();
      for (JsonObjectConst c : s["cards"].as<JsonArrayConst>())
        if (c["id"].is<const char *>())
          cards[c["id"].as<const char *>()] = c["on"] | false;
    } else if (strncmp(k, "remote", 6) == 0) {
      // The state's remote list: each button's text (remote_text).
      if (!s["remote"].is<JsonArrayConst>())
        continue;
      JsonVariantConst b = s["remote"][k[6] - '1'];
      if (b["v"].is<const char *>())
        out[k] = b["v"];
    } else if (strcmp(k, "live") == 0) {
      JsonArray live = out["live"].to<JsonArray>();
      for (const auto &l : kLeagues)
        if (game_leagues(live_mask) & league_bit(l.league))
          live.add(l.key);
    } else if (strcmp(k, "tz") == 0) {
      if (s["tz_name"].is<const char *>())
        out["tz"] = s["tz_name"];
    } else if (strcmp(k, "tzauto") == 0) {
      if (s["tz_auto"].is<bool>())
        out["tzauto"] = s["tz_auto"];
    } else if (strcmp(k, "sport") == 0) {
      // The sport row playing, or none: list then says what plays. Only in
      // Favorite teams: on a restore the row would switch the mode to it.
      const uint8_t row = (uint8_t) (sched >> 16);
      const char *sport = sched == 0                       ? s["sport"].as<const char *>()
                          : row >= 1 && row <= kSportCount ? kSportKeys[row - 1]
                                                           : "";
      if (sport != nullptr && (out["mode"] | (int) Mode::FAVORITES) == (int) Mode::FAVORITES)
        out["sport"] = *sport != '\0' ? sport : "none";
    } else if (sched != 0 && strcmp(k, "mode") == 0) {
      out["mode"] = (uint8_t) sched;
    } else if (sched != 0 && strcmp(k, "list") == 0) {
      out["list"] = (uint8_t) (sched >> 8);
    } else if (!s[k].isNull()) {
      out[k] = s[k];
    }
  }
  int panels = s["panels"] | 0;
  if (panels > 0)
    out["panels"] = panels;
  // Rows of modules, written only for a screen with more than one so a
  // backup of a single row reads the same as before there were rows.
  int rows = s["rows"] | 0;
  if (panels > 0 && rows > 1)
    out["rows"] = rows;
  if (brightness >= 0)
    out["brightness"] = brightness;
  if (scroll >= 0)
    out["speed"] = scroll;
}

// Pick the best game was on by default through this release, so a backup
// from it or older has "best": true on a panel nobody set. A restore leaves
// that out. A backup's version is the panel's own ("v2026.11.2", a beta
// "v2026.11.3-beta.812"); one missing or unreadable counts as old.
constexpr const char *kBestDefaultOnUntil = "2026.11.2";

inline bool backup_after_best_default_on(JsonVariantConst version) {
  const char *v = version | "";
  if (*v == 'v')
    v++;
  return version_newer(v, kBestDefaultOnUntil);
}

// What the panel can take, from the build and the running firmware.
struct SettingsTarget {
  std::string name;  // this panel's hostname, as the export writes it
  std::string nick;  // its nickname now
  std::string addr;  // and its own address (own_address.h)
  size_t fav_max{16};
  int panels{0};      // modules wide now; 0 when the build has no panel layout
  int max_panels{0};  // the most it drives
  int rows{1};        // rows of modules now
  int max_rows{1};    // the most it drives
  int big{0};         // what a bigger screen shows now (panel_shape.h kBigGame)
  bool serpentine{false};  // two rows wired with one upside down
  bool autoupd{false};
  bool beta{false};
  bool brightness{false};
  bool scroll{false};
};

struct SettingsImport {
  std::vector<SetOp> ops;  // in kSetKeys order, as apply_ops_ applies them
  bool backup{false};      // a whole backup: it names a mode, known here or not. A playlist edit doesn't
  int brightness{-1};      // -1: leave it
  int scroll{-1};
  bool restart{false};  // the screen's shape, or what two rows show, changes, so the panel restarts
  std::vector<std::string> skipped;  // "key" or "key=value" this firmware left out
  std::vector<std::string> kept;     // "nick", "panels": another panel's, this one keeps its own
  std::string error;  // why the document was refused; nothing was applied
};

// Does the import set what plays (the mode, a playlist, a sport or tournament
// row)? Then it is the owner's pick, and a schedule's playlist that was on
// lets go, as on a panel with no settings (apply_settings_).
// list beside lists is a playlist edit (the device page posts its playlists
// here), whose list only names the one playing after a rename (set_lists_
// keep), as apply_set_ reads it: not a pick. A backup always has mode (the
// export writes it), so a restore still counts.
inline bool settings_picks(const SettingsImport &in) {
  bool lists = false;
  for (const auto &op : in.ops)
    lists = lists || op.kind == SetKind::LISTS;
  for (const auto &op : in.ops)
    if (op.kind == SetKind::MODE || (op.kind == SetKind::LIST && !lists) || op.kind == SetKind::SPORT ||
        op.kind == SetKind::TOURNEY)
      return true;
  return false;
}

namespace detail {

// Refused: nothing to apply, only the reason.
inline bool settings_fail(SettingsImport &out, const std::string &why) {
  out = SettingsImport{};
  out.error = why;
  return false;
}

// A playlist's "was" as its '@was:' token (playlists.h ListName), nothing for
// one sent without. False when it isn't text.
inline bool settings_was(JsonVariantConst v, std::string &out) {
  if (v.isNull())
    return true;
  if (!v.is<const char *>())
    return false;
  out = std::string(",") + kListWas + list_name_clean(v.as<const char *>());
  return true;
}

// "nfl:6" a known team, "none"/"" no team. 1 known, 0 empty, -1 unknown to
// this firmware (newer, or a club that left its league), -2 not a team.
inline int settings_team(const std::string &v, TeamRef &t) {
  t = TeamRef{};
  if (v.empty() || v == "none")
    return 0;
  if (!parse_team_ref(v, t.league, t.id)) {
    // A league this firmware doesn't have reads like an unknown team.
    size_t colon = v.find(':');
    return colon != std::string::npos && colon > 0 && atoi(v.c_str() + colon + 1) > 0 ? -1 : -2;
  }
  return known_team(t.league, t.id) ? 1 : -1;
}

}  // namespace detail

// Checks a settings document and turns it into the ops POST /gameday/set
// would apply, in kSetKeys order. False with out.error when it is refused.
inline bool parse_settings(JsonVariantConst root, const SettingsTarget &target, SettingsImport &out) {
  out = SettingsImport{};
  if (!root.is<JsonObjectConst>())
    return detail::settings_fail(out, "Not a settings backup.");
  JsonObjectConst doc = root.as<JsonObjectConst>();
  if (!doc["schema"].is<int>())
    return detail::settings_fail(out, "Not a settings backup.");
  int schema = doc["schema"].as<int>();
  if (schema < 1)
    return detail::settings_fail(out, "Not a settings backup.");
  if (schema > kSettingsSchema)
    return detail::settings_fail(out, "This backup is from newer firmware. Update the panel, then restore it.");
  out.backup = !doc["mode"].isNull();
  // Saved from this panel (after a factory reset, say), not from another one.
  bool same_panel = !target.name.empty() && doc["name"].is<const char *>() && target.name == doc["name"].as<const char *>();
  // A sport row only plays in Favorite teams, and putting one on switches
  // the panel to that mode, so a backup of another mode (firmware before
  // this one wrote the row for every mode) restores without it.
  const bool favorites = !doc["mode"].is<int>() || doc["mode"].as<int>() == (int) Mode::FAVORITES;

  for (const char *key : kSetKeys) {
    JsonVariantConst v = doc[key];
    if (v.isNull())
      continue;
    std::string k = key;
    if ((k == "sport" && !favorites) || set_key_once(key) || set_key_secret(key))
      continue;
    SettingType type = setting_type(key);
    SetOp op;
    switch (type) {
      case SettingType::BOOL: {
        if (!v.is<bool>())
          return detail::settings_fail(out, k + " should be true or false.");
        if ((k == "autoupd" && !target.autoupd) || (k == "beta" && !target.beta) ||
            (k == "serpentine" && target.max_panels == 0)) {
          out.skipped.push_back(k);
          continue;
        }
        if (k == "best" && v.as<bool>() && !backup_after_best_default_on(doc["version"]))
          continue;  // the old default, not a choice: the panel keeps its own
        // How this panel's rows are cabled, like its shape: another panel's
        // backup leaves it, and a change restarts a screen with two rows.
        if (k == "serpentine") {
          const bool other = v.as<bool>() != target.serpentine;
          if (!same_panel) {
            if (other)
              out.kept.push_back(k);
            continue;
          }
          if (other && target.rows > 1)
            out.restart = true;
        }
        parse_set(k, v.as<bool>() ? "1" : "0", op, target.fav_max);
        break;
      }
      case SettingType::INT: {
        if (!v.is<int>())
          return detail::settings_fail(out, k + " should be a whole number.");
        int n = v.as<int>();
        if (k == "panels" && target.max_panels == 0) {
          out.skipped.push_back(k);
          continue;
        }
        // Out of range is left out and listed, not clamped as a single set
        // would: newer firmware may take more (another mode, a third panel).
        // A screen's shape is "panels" wide by "rows"; a backup with no
        // "rows" is one row.
        if (k == "panels" && !doc["rows"].isNull() && !doc["rows"].is<int>())
          return detail::settings_fail(out, "rows should be a whole number.");
        const int rows = k == "panels" ? (doc["rows"] | 1) : 1;
        bool in_range = k == "panels"    ? panel_shape::shape_ok(n, rows, target.max_panels, target.max_rows)
                        : k == "collide" ? n == 0 || n == 1
                                         : true;
        std::string text = std::to_string(n);
        if (rows > 1)
          text += "x" + std::to_string(rows);
        in_range = in_range && parse_set(k, text, op, target.fav_max);
        bool clamped = op.kind == SetKind::ROTATE || op.kind == SetKind::ROTSEC || op.kind == SetKind::LOCKON || op.kind == SetKind::RELEASE || op.kind == SetKind::TV_DELAY ||
                       op.kind == SetKind::MSGEVERY || op.kind == SetKind::NIGHT_LEVEL ||
                       op.kind == SetKind::PREGAME || op.kind == SetKind::WAKE_LEAD;
        if (!in_range || (clamped && op.value != n)) {
          out.skipped.push_back(k + "=" + text);
          continue;
        }
        const bool other_shape = n != target.panels || rows != target.rows;
        if (k == "panels" && !same_panel) {
          if (other_shape)
            out.kept.push_back(k);
          continue;
        }
        if (k == "panels")
          out.restart = other_shape;
        break;
      }
      case SettingType::TEXT: {
        if (!v.is<const char *>())
          return detail::settings_fail(out, k + " should be text.");
        std::string text = v.as<const char *>();
        if (k.size() == 4 && k.compare(0, 3, "fav") == 0) {
          TeamRef t;
          int r = detail::settings_team(text, t);
          if (r == -2)
            return detail::settings_fail(out, k + " should be a team like nfl:6, or none.");
          if (r == -1) {
            out.skipped.push_back(k + "=" + text);
            continue;
          }
          parse_set(k, r == 0 ? "none" : text, op, target.fav_max);
          break;
        }
        // A sport this firmware has no row for (newer firmware may have more)
        // is left out and listed, like a team it doesn't know.
        if ((k == "tz" && timezone_index(text.c_str()) < 0) || (k == "msgurl" && !msg_url_ok(text)) ||
            (k == "hook" && !hook_url_ok(text)) || (k == "addr" && !text.empty() && !addr_ok(addr_clean(text))) ||
            (k == "sport" && text != "none" && sport_row_from_key(text.c_str()) == 0) ||
            (k == "after" && after_parse(text) < 0) || (k == "records" && records_live_parse(text) < 0) ||
            (k == "teamup" && team_up_parse(text) < 0) ||
            (k == "big" && panel_shape::big_parse(text.c_str()) < 0) ||
#if LEAGUE_PFL()
            (k == "pflcards" && ufc_cards_from(text) < 0) ||
#endif
            (k == "ufccards" && ufc_cards_from(text) < 0)) {
          out.skipped.push_back(k + "=" + text);
          continue;
        }
        // Only a screen bigger than one card draws the choice, so only it
        // restarts.
        if (k == "big" && panel_shape::bigger(target.panels, target.rows) &&
            panel_shape::big_parse(text.c_str()) != target.big)
          out.restart = true;
        if ((k == "nick" || k == "addr") && !same_panel) {
          parse_set(k, text, op, target.fav_max);
          if (op.text != (k == "nick" ? target.nick : target.addr))
            out.kept.push_back(k);
          continue;
        }
        if (k == "leaderboards") {
          // A sport or league from newer firmware is left out and listed;
          // the sports this one has still restore.
          parse_set(k, text, op, target.fav_max);
          for (const auto &s : op.refused)
            out.skipped.push_back(k + "=" + s);
          op.refused.clear();
          if (op.named == 0)
            continue;
          break;
        }
        if (k == "rots")  // rows from newer firmware are left out and listed
          for (const auto &row : rot_left_out(text))
            out.skipped.push_back(k + "=" + row);
        if (k == "f1scenes" || k == "golfscenes" || k == "fllooks") {
          // A scene from newer firmware is left out and listed; the scenes
          // this one has still restore. A missing word isn't a scene.
          std::string known;
          for (size_t at = 0, end = 0; end != std::string::npos; at = end + 1) {
            end = text.find(',', at);
            const std::string scene = text.substr(at, end == std::string::npos ? end : end - at);
            if (scene.empty())
              return detail::settings_fail(out, k + " isn't a value the panel takes.");
            if (parse_set(k, scene, op, target.fav_max))
              known += (known.empty() ? "" : ",") + scene;
            else
              out.skipped.push_back(k + "=" + scene);
          }
          if (known.empty())
            continue;
          text = known;
        }
        if (k == "ufcfighters" && !text.empty()) {
          // A fighter past the panel's 8, or one it can't read, is left out
          // and listed; the others still restore.
          std::string known;
          uint32_t ids[kUfcFightersMax]{};
          uint8_t n = 0;
          for (size_t at = 0, end = 0; end != std::string::npos; at = end + 1) {
            end = text.find(',', at);
            const std::string one = text.substr(at, end == std::string::npos ? end : end - at);
            UfcFollow f{};
            const bool ok = ufc_fighters_from(one, f);
            const uint32_t id = f.fighter[0].id;
            if (one.empty() || (ok && std::find(ids, ids + n, id) != ids + n))
              continue;  // nothing between two commas, or a repeat
            if (!ok || n == kUfcFightersMax) {
              out.skipped.push_back(k + "=" + one);
              continue;
            }
            ids[n++] = id;
            known += (known.empty() ? "" : ",") + one;
          }
          if (known.empty())
            continue;
          text = known;
        }
        if (strncmp(k.c_str(), "remote", 6) == 0 && !parse_set(k, text, op, target.fav_max)) {
          // A team or sport this firmware doesn't know: left out and listed.
          out.skipped.push_back(k + "=" + text);
          continue;
        }
        if (!parse_set(k, text, op, target.fav_max))
          return detail::settings_fail(out, k + " isn't a value the panel takes.");
        break;
      }
      case SettingType::LIST: {
        if (!v.is<JsonArrayConst>())
          return detail::settings_fail(out, k + " should be a list.");
        JsonArrayConst list = v.as<JsonArrayConst>();
        for (JsonVariantConst e : list)
          if (!e.is<const char *>())
            return detail::settings_fail(out, k + " should be a list of text.");
        if (k == "live") {
          std::string keys;
          for (JsonVariantConst e : list) {
            const char *lk = e.as<const char *>();
            const LeagueInfo *info = league_by_key(lk);
            if (info == nullptr || leaderboard_sport(info->sport)) {
              out.skipped.push_back("live=" + std::string(lk));
              continue;
            }
            keys += (keys.empty() ? "" : ",") + std::string(lk);
          }
          parse_set(k, keys, op, target.fav_max);
          break;
        }
        // favs, slot by slot: an empty or unknown slot stays empty. Past
        // this firmware's most (newer firmware may hold more), the rest are
        // left out and listed.
        op.kind = SetKind::FAVS;
        for (JsonVariantConst e : list) {
          std::string text = e.as<const char *>();
          if (op.teams.size() == target.fav_max) {
            if (!text.empty() && text != "none")
              out.skipped.push_back("favs=" + text);
            continue;
          }
          TeamRef t;
          int r = detail::settings_team(text, t);
          if (r == -2)
            return detail::settings_fail(out, "favs should list teams like nfl:6.");
          if (r == -1) {
            out.skipped.push_back("favs=" + text);
            t = TeamRef{};
          }
          // A team already in an earlier slot leaves this one empty. Older
          // pages and fav1..fav4 could put one team in two slots, and that
          // panel's own backup has to restore.
          if (t.id != 0)
            for (const auto &f : op.teams)
              if (f == t)
                t = TeamRef{};
          op.teams.push_back(t);
          op.names.push_back(t.id != 0 && athlete_league(t.league) ? fav_ref_name(text) : std::string());
        }
        break;
      }
      case SettingType::PLAYLISTS: {
        // Into lists= text: "Name=nfl:6,ncaa:251;Name2=...". A team this
        // firmware doesn't know, a nameless playlist and any past the most
        // are left out and listed.
        const char *bad = "lists should be playlists like {\"n\": \"Football\", \"t\": [\"nfl:6\"]}.";
        if (!v.is<JsonArrayConst>())
          return detail::settings_fail(out, bad);
        std::string text;
        size_t kept = 0;
        for (JsonVariantConst e : v.as<JsonArrayConst>()) {
          if (!e.is<JsonObjectConst>() || !e["n"].is<const char *>() || !e["t"].is<JsonArrayConst>())
            return detail::settings_fail(out, bad);
          std::string name = list_name_clean(e["n"].as<const char *>());
          std::string refs;
          for (JsonVariantConst t : e["t"].as<JsonArrayConst>()) {
            if (!t.is<const char *>())
              return detail::settings_fail(out, bad);
            TeamRef ref;
            std::string r = t.as<const char *>();
            int known = detail::settings_team(r, ref);
            if (known == -2 || known == 0)
              return detail::settings_fail(out, "lists should list teams like nfl:6.");
            if (known == -1) {
              out.skipped.push_back("lists=" + name + ":" + r);
              continue;
            }
            refs += (refs.empty() ? "" : ",") + r;
          }
          // Its options as their tokens (playlists.h): days as digits, hours
          // as HH:MM, two switches. A wrong type refuses the document; hours
          // the panel can't read are left out and listed.
          ListOpt opt;
          if (!e["days"].isNull()) {
            if (!e["days"].is<const char *>())
              return detail::settings_fail(out, "lists days should be digits like \"06\" (0 Sunday to 6 Saturday).");
            list_opt_token("@d:" + std::string(e["days"].as<const char *>()), opt);
          }
          if (!e["start"].isNull() || !e["end"].isNull()) {
            if (!e["start"].is<const char *>() || !e["end"].is<const char *>())
              return detail::settings_fail(out, "lists start and end should be times like \"11:00\".");
            std::string hours = std::string(e["start"].as<const char *>()) + "-" + e["end"].as<const char *>();
            list_opt_token("@t:" + hours, opt);
            if (opt.start == 0 && opt.end == 0 && hours != "00:00-00:00" && hours != "0:00-0:00")
              out.skipped.push_back("lists=" + name + ":" + hours);
          }
          if (!e["only"].isNull()) {
            if (!e["only"].is<bool>())
              return detail::settings_fail(out, "lists only should be true or false.");
            if (e["only"].as<bool>())
              opt.flags |= LISTOPT_ONLY;
          }
          if (!e["today"].isNull()) {
            if (!e["today"].is<bool>())
              return detail::settings_fail(out, "lists today should be true or false.");
            list_opt_token(e["today"].as<bool>() ? "@today:1" : "@today:0", opt);
          }
          // Its color and icon as their tokens. One this firmware doesn't
          // have (from newer firmware) is left out and listed.
          uint8_t mark = 0;
          for (const char *key : {"color", "icon"}) {
            if (e[key].isNull())
              continue;
            if (!e[key].is<const char *>())
              return detail::settings_fail(out, std::string("lists ") + key + " should be a name like \"" +
                                                    (key[0] == 'c' ? "blue" : "star") + "\".");
            std::string v = e[key].as<const char *>();
            if (v.empty())
              continue;
            list_mark_token(std::string(key[0] == 'c' ? "@c:" : "@i:") + v, mark);
            if ((key[0] == 'c' ? list_color(mark) : list_icon(mark)) == 0)
              out.skipped.push_back("lists=" + name + ":" + key + "=" + v);
          }
          // Its sports as their tokens. A league this firmware doesn't have
          // (from newer firmware) is left out and listed. No lg at all (an
          // app or a backup from before sports): the playlist keeps the
          // sports it has now ('@lg').
          LeagueMask leagues = 0;
          std::string keep = e["lg"].isNull() ? ",@lg" : "";
          if (!e["lg"].isNull()) {
            if (!e["lg"].is<JsonArrayConst>())
              return detail::settings_fail(out, "lists lg should be leagues like [\"nfl\"].");
            for (JsonVariantConst k : e["lg"].as<JsonArrayConst>()) {
              if (!k.is<const char *>())
                return detail::settings_fail(out, "lists lg should be leagues like [\"nfl\"].");
              std::string key = k.as<const char *>();
              if (league_by_key(key.c_str()) == nullptr) {
                out.skipped.push_back("lists=" + name + ":lg=" + key);
                continue;
              }
              list_league_token("@lg:" + key, leagues);
            }
          }
          std::string was;
          if (!detail::settings_was(e["was"], was))
            return detail::settings_fail(out, "lists was should be the playlist's name before, or \"\" for a new one.");
          if (name.empty() || kept == (size_t) kListMax) {
            out.skipped.push_back("lists=" + name);
            continue;
          }
          kept++;
          text += (text.empty() ? "" : ";") + name + "=" + refs + list_opt_text(opt) + list_mark_text(mark) +
                  list_leagues_text(leagues) + keep + was;
        }
        parse_set(k, text, op, target.fav_max);
        break;
      }
      case SettingType::CARDS: {
        // Into cards= text: "next:1,clock:0". A card this firmware doesn't
        // have (from newer firmware) is left out and listed.
        const char *bad = "cards should be cards like {\"next\": true}.";
        if (!v.is<JsonObjectConst>())
          return detail::settings_fail(out, bad);
        std::string text;
        for (JsonPairConst p : v.as<JsonObjectConst>()) {
          if (!p.value().is<bool>())
            return detail::settings_fail(out, bad);
          std::string id = p.key().c_str();
          if (card_row(id) == nullptr) {
            out.skipped.push_back("cards=" + id);
            continue;
          }
          text += (text.empty() ? "" : ",") + id + (p.value().as<bool>() ? ":1" : ":0");
        }
        if (!parse_set(k, text, op, target.fav_max))
          continue;  // it names no card this firmware has
        break;
      }
      case SettingType::FX_PLAYLISTS: {
        // Into fxlists= text (fx_playlists.h): "Name=effect|palette|speed|
        // intensity|seconds,...,@shuffle;Name2=...". A wrong type refuses the
        // document; a nameless playlist, one named "None" (kFxListStop), any
        // past the most, an effect past the most and a name holding a
        // separator are left out and listed.
        // An effect this panel doesn't offer drops out when it is applied.
        const char *bad =
            "fxlists should be effect playlists like {\"n\": \"Party\", \"fx\": [{\"e\": \"Matrix\", \"w\": 15}]}.";
        if (!v.is<JsonArrayConst>())
          return detail::settings_fail(out, bad);
        std::string text;
        size_t kept = 0;
        for (JsonVariantConst l : v.as<JsonArrayConst>()) {
          if (!l.is<JsonObjectConst>() || !l["n"].is<const char *>() ||
              !(l["fx"].isNull() || l["fx"].is<JsonArrayConst>()) || !(l["shuffle"].isNull() || l["shuffle"].is<bool>()))
            return detail::settings_fail(out, bad);
          std::string name = list_name_clean(l["n"].as<const char *>());
          if (name.empty() || name == kFxListStop || kept == (size_t) kFxListMax) {
            out.skipped.push_back("fxlists=" + name);
            continue;
          }
          std::string body;
          size_t effects = 0;
          for (JsonVariantConst e : l["fx"].as<JsonArrayConst>()) {
            if (!e.is<JsonObjectConst>() || !e["e"].is<const char *>() || !(e["p"].isNull() || e["p"].is<const char *>()))
              return detail::settings_fail(out, bad);
            std::string fx = e["e"].as<const char *>(), pal = e["p"] | "";
            for (const char *key : {"s", "i", "w"})
              if (!e[key].isNull() && !e[key].is<int>())
                return detail::settings_fail(out, std::string("fxlists ") + key + " should be a whole number.");
            int sp = e["s"] | (int) kFxSpeedDefault, in = e["i"] | (int) kFxIntensityDefault;
            int w = e["w"] | (int) kFxWaitSeconds[kFxWaitDefault];
            if (sp < 0 || sp > 255 || in < 0 || in > 255)
              return detail::settings_fail(out, "fxlists speed and intensity should be 0 to 255.");
            if (effects == (size_t) kFxEntryMax || fx.find_first_of("|,;=") != std::string::npos ||
                pal.find_first_of("|,;=") != std::string::npos) {
              out.skipped.push_back("fxlists=" + name + ":" + fx);
              continue;
            }
            effects++;
            body += (body.empty() ? "" : ",") + fx + "|" + pal + "|" + std::to_string(sp) + "|" + std::to_string(in) +
                    "|" + std::to_string(kFxWaitSeconds[fx_wait_step(w)]);
          }
          if (l["shuffle"] | false)
            body += body.empty() ? "@shuffle" : ",@shuffle";
          std::string was;
          if (!detail::settings_was(l["was"], was))
            return detail::settings_fail(out,
                                         "fxlists was should be the playlist's name before, or \"\" for a new one.");
          kept++;
          text += (text.empty() ? "" : ";") + name + "=" + body + was;
        }
        parse_set(k, text, op, target.fav_max);
        break;
      }
      case SettingType::NONE:
        out.skipped.push_back(k);
        continue;
    }
    out.ops.push_back(op);
  }

  // The same start and end would turn the schedule on and never run it: the
  // end is left out, and the panel keeps the end it has.
  const SetOp *night_start = nullptr;
  for (const auto &op : out.ops)
    if (op.kind == SetKind::NIGHT_START)
      night_start = &op;
  for (size_t i = 0; night_start != nullptr && i < out.ops.size(); i++) {
    if (out.ops[i].kind == SetKind::NIGHT_END && out.ops[i].value == night_start->value) {
      out.skipped.push_back("nightend=" + night_time_text((uint16_t) out.ops[i].value));
      out.ops.erase(out.ops.begin() + i);
      break;
    }
  }

  // The old scale's "scroll" isn't read: the unknown keys below list it.
  for (const char *n : {"brightness", "speed"}) {
    JsonVariantConst v = doc[n];
    if (v.isNull())
      continue;
    bool bright = n[0] == 'b';
    int lo = bright ? 1 : kScrollMin, hi = bright ? 255 : kScrollMax;
    if (!v.is<int>())
      return detail::settings_fail(out, std::string(n) + " should be a whole number.");
    if (v.as<int>() < lo || v.as<int>() > hi || !(bright ? target.brightness : target.scroll)) {
      out.skipped.push_back(std::string(n) + "=" + std::to_string(v.as<int>()));
      continue;
    }
    (bright ? out.brightness : out.scroll) = v.as<int>();
  }

  // Keys no part of this firmware reads: from newer firmware, or not settings.
  for (JsonPairConst p : doc) {
    const char *k = p.key().c_str();
    bool known = strcmp(k, "schema") == 0 || strcmp(k, "version") == 0 || strcmp(k, "name") == 0 ||
                 strcmp(k, "brightness") == 0 || strcmp(k, "speed") == 0 || strcmp(k, "rows") == 0;
    for (const char *s : kSetKeys)
      known = known || (strcmp(k, s) == 0 && !set_key_once(s) && !set_key_secret(s));
    if (!known)
      out.skipped.push_back(k);
  }
  return true;
}

// The reply to an import: {"ok":true,"restart":false,"skipped":[...]}.
inline std::string settings_reply(const SettingsImport &in) {
  JsonDocument doc(detail::json_allocator());
  if (!in.error.empty()) {
    doc["error"] = in.error;
  } else {
    doc["ok"] = true;
    doc["restart"] = in.restart;
    JsonArray skipped = doc["skipped"].to<JsonArray>();
    for (const auto &s : in.skipped)
      skipped.add(s);
    JsonArray kept = doc["kept"].to<JsonArray>();
    for (const auto &k : in.kept)
      kept.add(k);
  }
  std::string body;
  serializeJson(doc, body);
  return body;
}

}  // namespace espn
