// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// This game's leaders at halftime and the final: each side's top lines from
// ESPN's game summary, read once at the break and once at the final, never on
// the live poll, and the card that shows them. Pure, with no ESPHome
// includes, so the host tests compile it directly.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "board_turns.h"
#include "espn_parse.h"
#include "line_score.h"
#include "panel_text.h"

namespace espn {

// When the summary is read: at the break (football and basketball halftime,
// hockey's second intermission, baseball after the 5th) and at the final.
enum class LeadersStage : uint8_t { NONE, HALF, FINAL };

inline const char *leaders_stage_name(LeadersStage s) {
  switch (s) {
    case LeadersStage::HALF:
      return "halftime";
    case LeadersStage::FINAL:
      return "final";
    default:
      return "none";
  }
}

// The stage the board's game is at, NONE between them. Soccer never: the
// summary's leaders there are shots and passes, and the goal scorers are
// already on the ticker. Nor volleyball or lacrosse: ESPN's summary has no
// players' stats.
inline LeadersStage leaders_stage(const GameSnapshot &g) {
  if (!g.valid || g.sport == Sport::SOCCER || g.sport == Sport::VOLLEYBALL || is_lacrosse(g.sport))
    return LeadersStage::NONE;
  if (g.state == GameState::POST)
    return g.completed ? LeadersStage::FINAL : LeadersStage::NONE;
  if (g.state != GameState::IN)
    return LeadersStage::NONE;
  switch (g.sport) {
    case Sport::FOOTBALL:
    case Sport::BASKETBALL:
      return at_halftime(g) ? LeadersStage::HALF : LeadersStage::NONE;
    case Sport::HOCKEY:
      // "End of 2nd" (status END_PERIOD), then "20:00 - 3rd" until the
      // faceoff; a shootout never has period 2.
      return (g.period == 2 && g.short_detail.rfind("End", 0) == 0) || (g.period == 3 && hockey_late_intermission(g))
                 ? LeadersStage::HALF
                 : LeadersStage::NONE;
    case Sport::BASEBALL:
      // Halfway: after the 5th, softball's 4th
      return g.period == (g.mlb.innings + 1) / 2 && (g.mlb.half == Half::MID || g.mlb.half == Half::END)
                 ? LeadersStage::HALF
                 : LeadersStage::NONE;
    default:
      return LeadersStage::NONE;
  }
}

// The most lines a side gets: football's passing, rushing and receiving.
static constexpr uint8_t kLeaderLines = 3;

// One leader: the surname and the stat, kept apart so a long name can be cut
// to the card's width without touching the number.
struct LeaderLine {
  std::string name;  // "Prescott"
  std::string stat;  // "212 yds 3 TD"
};

struct LeaderSide {
  LeaderLine lines[kLeaderLines];
  uint8_t count{0};
  void add(const std::string &name, const std::string &stat) {
    if (this->count >= kLeaderLines || name.empty() || stat.empty())
      return;
    this->lines[this->count++] = {name, stat};
  }
};

// One read of the summary, oriented like the GameSnapshot it was read for.
struct GameLeaders {
  bool valid{false};
  std::string event_id;
  LeadersStage stage{LeadersStage::NONE};
  LeaderSide team, opp;
  bool any() const { return this->team.count > 0 || this->opp.count > 0; }
};

// How the firmware retries a summary read that failed: once a minute, up to
// three times, then it lets that stage go.
static constexpr uint8_t kLeadersTries = 3;
static constexpr uint32_t kLeadersRetryMs = 60 * 1000;

// How many games' leaders are kept: one for each favorite there can be
// (FAV_MAX in gameday.h), so finals that take turns on the board
// are each read once.
static constexpr size_t kLeadersGames = 16;

// The leaders of the board's games: what each read brought, and the tries for
// the stage each game is at. Main loop only. It is about 6 KB, so the
// component keeps it in PSRAM.
struct LeadersBook {
  struct Entry {
    GameLeaders leaders;       // valid once this stage was read
    std::string event_id;      // "" for a free place
    LeadersStage stage{LeadersStage::NONE};
    uint8_t tries{0};          // reads started for the stage
    bool half_shown{false};    // the halftime card has had its one turn
    uint32_t tried_ms{0};      // when the last one started
    uint32_t our_id{0};        // the team it was read for: leaders.team is this one's
    uint32_t order{0};         // which game was tried last, for the place to give up
  };
  std::array<Entry, kLeadersGames> games;
  uint32_t order{0};

  Entry *find(const std::string &event_id) {
    if (event_id.empty())
      return nullptr;
    for (Entry &e : this->games)
      if (e.event_id == event_id)
        return &e;
    return nullptr;
  }
  const Entry *find(const std::string &event_id) const { return const_cast<LeadersBook *>(this)->find(event_id); }

  // This game's leaders as read at this stage, nullptr when they weren't.
  const GameLeaders *read_at(const std::string &event_id, LeadersStage stage) const {
    const Entry *e = this->find(event_id);
    return e != nullptr && e->stage == stage && e->leaders.valid ? &e->leaders : nullptr;
  }

  // Is a read for the game at this stage due? Not once it was read, with or
  // without leaders in it, nor after kLeadersTries that failed.
  bool due(const std::string &event_id, LeadersStage stage, uint32_t now) const {
    const Entry *e = this->find(event_id);
    if (e == nullptr || e->stage != stage)
      return true;
    return !e->leaders.valid && e->tries < kLeadersTries && now - e->tried_ms >= kLeadersRetryMs;
  }

  // A read starts. A game not in the book takes a free place, else the place
  // of the one tried longest ago.
  // our_id: the board's own side, which the leaders' sides go by.
  void start(const std::string &event_id, LeadersStage stage, uint32_t our_id, uint32_t now) {
    Entry *e = this->find(event_id);
    if (e == nullptr) {
      e = &this->games[0];
      for (Entry &g : this->games)
        if (g.order < e->order)
          e = &g;
      *e = Entry{};
      e->event_id = event_id;
    }
    if (e->stage != stage) {
      e->stage = stage;
      e->tries = 0;
      e->leaders = GameLeaders{};
      e->half_shown = false;
    }
    e->our_id = our_id;
    e->tries++;
    e->tried_ms = now;
    e->order = ++this->order;
  }

  // The card's turn ended (event: card_event): at halftime it shows once.
  void turn_taken(uint32_t event) {
    for (Entry &e : this->games)
      if (e.stage == LeadersStage::HALF && card_event(e.event_id) == event)
        e.half_shown = true;
  }

  // The game is on the board from the other side than it was read for (two
  // favorites that played each other have a card each): its lines change
  // sides, with no second read.
  bool other_side(const std::string &event_id, uint32_t our_id) const {
    const Entry *e = this->find(event_id);
    return e != nullptr && e->our_id != our_id;
  }

  // The read brought the leaders.
  void done(const GameLeaders &l) {
    Entry *e = this->find(l.event_id);
    if (e != nullptr && e->stage == l.stage)
      e->leaders = l;
  }
};

namespace detail {

// "D. Prescott" to "Prescott"; "M. Penix Jr." keeps the suffix. The ticker's
// season leaders (espn_parse.cpp) use it as it is.
inline std::string leader_short_surname(const std::string &short_name) {
  std::string name = short_name;
  while (name.size() > 3 && name[1] == '.' && name[2] == ' ')
    name.erase(0, 3);
  return name;
}

// The same, folded to what the panel's fonts draw (panel_text.h), so
// "L. Dončić" is "Doncic".
inline std::string leader_surname(const std::string &short_name) {
  return ::esphome::gameday::panel_text(leader_short_surname(short_name));
}

// Characters, not bytes: a Latin-1 letter the fonts keep ("Peña") is two
// bytes and one glyph.
inline size_t glyph_count(const std::string &s) {
  size_t n = 0;
  for (unsigned char c : s)
    if ((c & 0xC0) != 0x80)
      n++;
  return n;
}

// The first n characters, never cutting one in half.
inline std::string glyph_prefix(const std::string &s, size_t n) {
  size_t i = 0, g = 0;
  for (; i < s.size(); i++) {
    if (((unsigned char) s[i] & 0xC0) != 0x80) {
      if (g == n)
        break;
      g++;
    }
  }
  return s.substr(0, i);
}

// The yards and touchdowns in ESPN's football displayValue, "15/27, 212
// YDS, 3 TD, 1 INT" or "25 CAR, 155 YDS, 1 TD", as written. tds is "" for
// "0 TD" as for none.
inline void football_yards_tds(const std::string &display_value, std::string &yards, std::string &tds) {
  yards.clear();
  tds.clear();
  size_t start = 0;
  while (start <= display_value.size()) {
    size_t comma = display_value.find(", ", start);
    std::string tok = display_value.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
    size_t sp = tok.find(' ');
    if (sp != std::string::npos) {
      std::string num = tok.substr(0, sp), unit = tok.substr(sp + 1);
      if (unit == "YDS")
        yards = num;
      else if (unit == "TD" && num != "0")
        tds = num;
    }
    if (comma == std::string::npos)
      break;
    start = comma + 2;
  }
}

// A football game line: "212 yds 3 TD", "62 yds" with no touchdowns. ""
// when the line has no yards.
inline std::string football_game_stat(const std::string &display_value) {
  std::string yards, tds;
  football_yards_tds(display_value, yards, tds);
  if (yards.empty())
    return "";
  return tds.empty() ? yards + " yds" : yards + " yds " + tds + " TD";
}

// A whole number above 0 from ESPN's displayValue, else -1.
inline int leader_count(const std::string &value) {
  if (value.empty() || value.size() > 4)
    return -1;
  for (char c : value)
    if (c < '0' || c > '9')
      return -1;
  int n = atoi(value.c_str());
  return n > 0 ? n : -1;
}

// "2 goals", "1 assist", "40 pts": a count with its word.
inline std::string count_stat(const std::string &value, const char *one, const char *many) {
  int n = leader_count(value);
  if (n < 0)
    return "";
  return std::to_string(n) + " " + (n == 1 ? one : many);
}

// The column of a box score label ("IP", "ER") in the group's labels, -1 when
// the group has no such column.
inline int stat_column(const std::vector<std::string> &labels, const char *label) {
  for (size_t i = 0; i < labels.size(); i++)
    if (labels[i] == label)
      return (int) i;
  return -1;
}

inline std::string stat_at(const std::vector<std::string> &stats, int col) {
  return col >= 0 && (size_t) col < stats.size() ? stats[col] : std::string();
}

// A pitcher's line from the box score's pitching group: "4.0 IP 2 ER 6 K".
// "" without innings.
inline std::string pitching_stat(const std::vector<std::string> &labels, const std::vector<std::string> &stats) {
  std::string ip = stat_at(stats, stat_column(labels, "IP"));
  if (ip.empty() || ip == "0.0")
    return "";
  std::string out = ip + " IP";
  std::string er = stat_at(stats, stat_column(labels, "ER"));
  if (!er.empty())
    out += " " + er + " ER";
  std::string k = stat_at(stats, stat_column(labels, "K"));
  if (!k.empty())
    out += " " + k + " K";
  return out;
}

// A hitter's line from the batting group: hits for at-bats, then the home
// runs when there were any, else the runs batted in: "2-6 2 RBI", "1-4 1 HR".
// "" without a hit.
inline std::string batting_stat(const std::vector<std::string> &labels, const std::vector<std::string> &stats) {
  std::string hab = stat_at(stats, stat_column(labels, "H-AB"));
  if (hab.empty() || hab[0] == '0')
    return "";
  std::string out = hab;
  int hr = leader_count(stat_at(stats, stat_column(labels, "HR")));
  int rbi = leader_count(stat_at(stats, stat_column(labels, "RBI")));
  if (hr > 0)
    out += " " + std::to_string(hr) + " HR";
  else if (rbi > 0)
    out += " " + std::to_string(rbi) + " RBI";
  return out;
}

// Which hitter leads: hits first, then runs batted in, then home runs. Each
// is as leader_count() reads it (-1 for none).
inline bool batter_before(int h_a, int rbi_a, int hr_a, int h_b, int rbi_b, int hr_b) {
  if (h_a != h_b)
    return h_a > h_b;
  if (rbi_a != rbi_b)
    return rbi_a > rbi_b;
  return hr_a > hr_b;
}

// A name keeps at least this many characters when it is cut.
static constexpr size_t kLeaderNameMin = 3;

// Does the line fit max_chars whole, its name cut to no fewer than three?
inline bool leader_fits(const LeaderLine &l, size_t max_chars) {
  return std::min(glyph_count(l.name), kLeaderNameMin) + 1 + l.stat.size() <= max_chars;
}

// The line as the card draws it, at most max_chars: the name is cut first,
// keeping at least three characters. A stat still too long loses whole
// pairs from its end ("212 yds 3 TD" to "212 yds"), never part of a number;
// its first pair always stays.
inline std::string fit_leader(const LeaderLine &l, size_t max_chars) {
  std::string line = l.name + " " + l.stat;
  if (glyph_count(line) <= max_chars)
    return line;
  std::string stat = l.stat;  // digits and units: one byte a character
  const size_t name_len = glyph_count(l.name);
  const size_t name_min = std::min(name_len, kLeaderNameMin);
  while (name_min + 1 + stat.size() > max_chars) {
    // The last two words: a number and its unit ("3 TD", "6 K").
    size_t cut = stat.rfind(' ');
    cut = cut == std::string::npos || cut == 0 ? std::string::npos : stat.rfind(' ', cut - 1);
    if (cut == std::string::npos || cut == 0)
      break;
    stat.resize(cut);
  }
  size_t room = max_chars > stat.size() + 1 ? max_chars - stat.size() - 1 : 0;
  if (room < name_min)
    room = name_min;
  return glyph_prefix(l.name, std::min(room, name_len)) + " " + stat;
}

}  // namespace detail

// The card laid out for a display width_px wide. Pure, so the host tests
// check the text; firmware/pages/gameday-live.yaml draws it.
struct LeadersCardText {
  // 0 when there is nothing to draw, else the Spleen font's height for the
  // lines: 12 (6 px a character) or 8 (5 px).
  uint8_t font{0};
  // 128 wide and up: each side is a block with its logo at half size over
  // its abbreviation down the left, and its lines to the right. Narrower:
  // the abbreviation on one row and the top line under it, per side.
  bool logos{false};
  uint8_t text_x{0};       // where the lines start, px
  uint8_t pitch{0};        // px from one line to the next
  uint8_t block_h{0};      // px per side
  std::string team_body;   // the lines, '\n' between them
  std::string opp_body;
};

// The half-size logo (16 px) with the abbreviation 17 px down, in px.
static constexpr int kLeaderLogoBlock = 26;

// Pixels per character and lines per side decide the font: the big one when
// both sides have at most two lines that fit it, so basketball and hockey
// read from across the room; football's three lines a side and baseball's
// pitching line take the small one.
// other_side: the board has the game from the other side than l (LeadersBook).
inline LeadersCardText leaders_card_text(const GameLeaders &l, int width_px, int height_px = 55,
                                         bool other_side = false) {
  LeadersCardText out;
  if (!l.valid || !l.any())
    return out;
  const LeaderSide &team = other_side ? l.opp : l.team, &opp = other_side ? l.team : l.opp;
  const uint8_t lines = std::max(l.team.count, l.opp.count);
  auto body = [](const LeaderSide &s, size_t max_chars, uint8_t take) {
    std::string b;
    for (uint8_t i = 0; i < s.count && i < take; i++) {
      if (!b.empty())
        b += '\n';
      b += detail::fit_leader(s.lines[i], max_chars);
    }
    return b;
  };
  if (width_px < 128) {
    // One line a side under its abbreviation, in the small font.
    out.font = 8;
    out.pitch = 9;
    out.block_h = 18;
    out.text_x = 0;
    size_t chars = (size_t) width_px / 5;
    out.team_body = body(team, chars, 1);
    out.opp_body = body(opp, chars, 1);
    return out;
  }
  out.logos = true;
  out.text_x = 22;  // a 16 px logo, or a four letter abbreviation, and a gap
  const int avail = height_px / 2;
  // The big font only when every line fits it whole: a pitcher's
  // "4.0 IP 2 ER 6 K" doesn't, so baseball takes the small one.
  const size_t big_chars = (size_t) (width_px - out.text_x) / 6;
  bool big_fits = true;
  for (const LeaderSide *s : {&l.team, &l.opp})
    for (uint8_t i = 0; i < s->count; i++)
      big_fits = big_fits && detail::leader_fits(s->lines[i], big_chars);
  // Two lines a side keep the big font's 13 px pitch in either font, so they
  // sit level with the logo and the abbreviation.
  out.font = lines <= 2 && 2 * 13 <= avail && big_fits ? 12 : 8;
  out.pitch = lines <= 2 && 2 * 13 <= avail ? 13 : 9;
  // A block holds the half-size logo with the abbreviation under it (26 px)
  // however few lines it has.
  out.block_h = (uint8_t) std::min(std::max((int) lines * out.pitch, kLeaderLogoBlock), avail);
  size_t chars = (size_t) (width_px - out.text_x) / (out.font == 12 ? 6 : 5);
  out.team_body = body(team, chars, kLeaderLines);
  out.opp_body = body(opp, chars, kLeaderLines);
  return out;
}

// ---- parsing ---------------------------------------------------------------------

// The summary endpoint: the game's box score, leaders, plays and more,
// 400 KB to 1.2 MB on the wire.
std::string summary_url(League league, const std::string &event_id);

namespace detail {

// The fields read from the summary: the event id to check the document is
// the game asked for, and per sport the leaders (football, basketball,
// hockey) or the box score's players (baseball, whose summary has no
// leaders). Everything else, the plays and drives that make up most of the
// document, is skipped as it streams.
inline void fill_summary_filter(JsonObject f, Sport sport) {
  keep(keep_in(f, "header"), {"id"});
  if (sport == Sport::BASEBALL) {
    JsonObject p = keep_each(keep_in(f, "boxscore"), "players");
    keep(keep_in(p, "team"), {"id"});
    JsonObject s = keep_each(p, "statistics");
    keep(s, {"type", "labels"});
    JsonObject a = keep_each(s, "athletes");
    keep(a, {"stats"});
    keep(keep_in(a, "athlete"), {"shortName"});
    return;
  }
  JsonObject l = keep_each(f, "leaders");
  keep(keep_in(l, "team"), {"id"});
  JsonObject cat = keep_each(l, "leaders");
  keep(cat, {"name"});
  JsonObject top = keep_each(cat, "leaders");
  keep(top, {"displayValue"});
  keep(keep_in(top, "athlete"), {"shortName"});
}

// One side's top entry in a leaders category, null when it has none.
inline JsonObjectConst summary_top(JsonObjectConst side, const char *name) {
  for (JsonObjectConst cat : side["leaders"].as<JsonArrayConst>())
    if (str_or_empty(cat["name"]) == name)
      return cat["leaders"][0];
  return JsonObjectConst();
}

inline std::vector<std::string> string_list(JsonArrayConst a) {
  std::vector<std::string> out;
  for (JsonVariantConst v : a)
    out.push_back(str_or_empty(v));
  return out;
}

// Football, basketball and hockey, from the summary's leaders.
inline void side_from_leaders(JsonObjectConst side, Sport sport, LeaderSide &out) {
  auto name = [](JsonObjectConst top) { return leader_surname(str_or_empty(top["athlete"]["shortName"])); };
  auto value = [](JsonObjectConst top) { return str_or_empty(top["displayValue"]); };
  if (sport == Sport::FOOTBALL) {
    for (const char *cat : {"passingYards", "rushingYards", "receivingYards"}) {
      JsonObjectConst top = summary_top(side, cat);
      out.add(name(top), football_game_stat(value(top)));
    }
  } else if (sport == Sport::BASKETBALL) {
    JsonObjectConst pts = summary_top(side, "points"), reb = summary_top(side, "rebounds");
    out.add(name(pts), count_stat(value(pts), "pt", "pts"));
    out.add(name(reb), count_stat(value(reb), "reb", "reb"));
  } else if (sport == Sport::HOCKEY) {
    JsonObjectConst g = summary_top(side, "goals"), a = summary_top(side, "assists");
    out.add(name(g), count_stat(value(g), "goal", "goals"));
    out.add(name(a), count_stat(value(a), "assist", "assists"));
  }
}

// Baseball, from the box score: the starting pitcher's line (first in the
// pitching group) and the top hitter's.
inline void side_from_boxscore(JsonObjectConst side, LeaderSide &out) {
  LeaderLine pitcher, batter;
  int best_h = -1, best_rbi = -1, best_hr = -1;
  for (JsonObjectConst group : side["statistics"].as<JsonArrayConst>()) {
    std::string type = str_or_empty(group["type"]);
    std::vector<std::string> labels = string_list(group["labels"]);
    for (JsonObjectConst a : group["athletes"].as<JsonArrayConst>()) {
      std::string name = leader_surname(str_or_empty(a["athlete"]["shortName"]));
      std::vector<std::string> stats = string_list(a["stats"]);
      if (type == "pitching") {
        if (pitcher.name.empty()) {
          std::string line = pitching_stat(labels, stats);
          if (!line.empty())
            pitcher = {name, line};
        }
      } else if (type == "batting") {
        int h = leader_count(stat_at(stats, stat_column(labels, "H")));
        int rbi = leader_count(stat_at(stats, stat_column(labels, "RBI")));
        int hr = leader_count(stat_at(stats, stat_column(labels, "HR")));
        if (h > 0 && batter_before(h, rbi, hr, best_h, best_rbi, best_hr)) {
          std::string line = batting_stat(labels, stats);
          if (!line.empty()) {
            batter = {name, line};
            best_h = h;
            best_rbi = rbi;
            best_hr = hr;
          }
        }
      }
    }
  }
  out.add(pitcher.name, pitcher.stat);
  out.add(batter.name, batter.stat);
}

}  // namespace detail

// Parses a summary document (summary_url) for the game's leaders. Returns
// false on a JSON error, a document cut short, or a document for some other
// game than event_id; a game with no leaders yet parses as valid with no
// lines. our_team_id picks which side is `team`.
template<typename TInput>
bool parse_summary(TInput &input, Sport sport, uint32_t our_team_id, const std::string &event_id, LeadersStage stage,
                   GameLeaders &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_summary_filter(filter.to<JsonObject>(), sport);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                              DeserializationOption::NestingLimit(40));
  if (err)
    return false;
  if (detail::str_or_empty(doc["header"]["id"]) != event_id)
    return false;
  GameLeaders l;
  l.event_id = event_id;
  l.stage = stage;
  JsonArrayConst sides = sport == Sport::BASEBALL ? doc["boxscore"]["players"].as<JsonArrayConst>()
                                                  : doc["leaders"].as<JsonArrayConst>();
  for (JsonObjectConst side : sides) {
    bool ours = (uint32_t) atol(detail::str_or_empty(side["team"]["id"]).c_str()) == our_team_id;
    LeaderSide &s = ours ? l.team : l.opp;
    if (sport == Sport::BASEBALL)
      detail::side_from_boxscore(side, s);
    else
      detail::side_from_leaders(side, sport, s);
  }
  l.valid = true;
  out = l;
  return true;
}

bool parse_summary_str(const std::string &json, Sport sport, uint32_t our_team_id, const std::string &event_id,
                       LeadersStage stage, GameLeaders &out);

}  // namespace espn
