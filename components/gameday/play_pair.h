// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// A basketball play as two rows (story_rows.h): whose play and what it was
// ("FAMU three"), then who and from where ("Baker Jr. from 25 feet"). Read
// from ESPN's play text: baskets, misses ("IOWA miss" over "Wright layup"),
// free throws, rebounds, steals, blocks, fouls and turnovers. Substitutions,
// jump balls and reviews have none, and neither has a play this can't read
// for certain.
//
// Pure, with no ESPHome includes, so the host tests build it.

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "espn_parse.h"
#include "game_leaders.h"
#include "panel_text.h"

namespace espn {

// The panel's 5 px font: 25 characters on a 128-wide row.
static constexpr size_t kRowChars = 25;

// Letters drawn, for a C string.
inline size_t row_glyphs(const char *s) {
  size_t n = 0;
  for (; *s != '\0'; s++)
    n += ((unsigned char) *s & 0xC0) != 0x80;
  return n;
}

// The first of the forms that fits the row, into out; "" when none does.
template<size_t N> inline void fit_row(char (&out)[N], const std::string &a, const std::string &b = "",
                                       const std::string &c = "") {
  out[0] = '\0';
  for (const std::string *s : {&a, &b, &c})
    if (!s->empty() && detail::glyph_count(*s) <= kRowChars && s->size() < N) {
      memcpy(out, s->c_str(), s->size() + 1);
      return;
    }
}

enum class PlayKind : uint8_t { NONE, BASKET, FREE_THROW, MISS, REBOUND, FOUL, OTHER };

struct PlayPair {
  uint8_t side{0};     // whose: 1 ours, 2 theirs; 0 for no play worth showing
  bool basket{false};  // points went up with it
  PlayKind kind{PlayKind::NONE};
  // A free throw: ESPN's "2 of 3" (1 of 1 when it numbers none).
  uint8_t shot{0}, of{0};
  char what[24]{};     // "three", "driving layup", "steal"
  char who[40]{};      // "Baker Jr.", "" when ESPN names nobody
  uint32_t who_id{0};  // the full name, hashed: two players can share a last name
  char detail[56]{};   // row 4, "Baker Jr. from 25 feet", at most kRowChars; "" for none
  // The basket in one piece, "Baker Jr. three" (a run's end, a lead change).
  std::string who_what() const {
    return this->who[0] == '\0' ? std::string(this->what) : std::string(this->who) + " " + this->what;
  }
};

namespace detail {

// "Antonio Baker Jr." to "Baker Jr.": ESPN's play text has full names.
// Nothing for "team".
inline std::string play_surname(const std::string &full) {
  if (full.empty() || full == "team" || full == "Team")
    return "";
  const size_t sp = full.find(' ');
  return sp == std::string::npos ? full : full.substr(sp + 1);
}

inline bool ends_with(const std::string &s, const char *tail) {
  const size_t n = strlen(tail);
  return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}

inline bool play_has(const std::string &s, const char *word) { return s.find(word) != std::string::npos; }

// "three", "driving layup", "floater" from what follows "makes ".
inline const char *shot_kind(const std::string &shot, int points) {
  if (points == 1 || play_has(shot, "free throw"))
    return "free throw";
  if (points >= 3 || play_has(shot, "three point"))
    return "three";
  if (play_has(shot, "alley oop"))
    return play_has(shot, "dunk") ? "alley-oop dunk" : "alley-oop";
  if (play_has(shot, "dunk"))
    return "dunk";
  if (play_has(shot, "tip "))
    return "tip-in";
  if (play_has(shot, "layup"))
    return play_has(shot, "driving") ? "driving layup" : "layup";
  if (play_has(shot, "hook"))
    return "hook shot";
  if (play_has(shot, "floating"))
    return "floater";
  if (play_has(shot, "jump"))
    return "jumper";
  return "basket";
}

// ESPN's "free throw 2 of 3" into shot and of; 1 of 1 for one it doesn't
// number (a technical).
inline void free_throw_number(const std::string &shot, uint8_t &k, uint8_t &n) {
  k = n = 1;
  const size_t of = shot.rfind(" of ");
  if (of == std::string::npos || of == 0 || of + 4 >= shot.size())
    return;
  const int a = shot[of - 1] - '0', b = shot[of + 4] - '0';
  if (a >= 1 && a <= b && b <= 3) {
    k = (uint8_t) a;
    n = (uint8_t) b;
  }
}

// "Cooper makes the 2nd", for a free throw whose earlier ones weren't all
// read (story.h counts the rest).
inline std::string free_throw_words(const std::string &who, bool made, int k, int n) {
  static const char *const kNth[] = {"it", "the 1st", "the 2nd", "the 3rd"};
  const std::string verb = who.empty() ? (made ? "Makes " : "Misses ") : who + (made ? " makes " : " misses ");
  return verb + kNth[n == 1 ? 0 : k];
}

// The name before a foul's kind, "Jalen Duren shooting" to "Jalen Duren" and
// "shooting". False for a kind this doesn't know: the name can't be cut off
// it for certain.
inline bool foul_kind(std::string &name, const char *&kind) {
  static const char *const kKinds[][2] = {{" personal take", ""},   {" double personal", ""}, {" personal", ""},
                                          {" shooting", "shooting"}, {" loose ball", "loose ball"},
                                          {" offensive", "offensive"}, {" away from play", ""},
                                          {" flagrant", "flagrant"}, {" technical", "technical"},
                                          {" clear path", "clear path"}};
  for (const auto &k : kKinds) {
    if (ends_with(name, k[0])) {
      name.resize(name.size() - strlen(k[0]));
      kind = k[1];
      return true;
    }
  }
  return false;
}

}  // namespace detail

inline bool play_pair(const GameSnapshot &g, PlayPair &p) {
  using detail::ends_with;
  using detail::play_has;
  using detail::play_surname;
  p = PlayPair();
  if (g.sport != Sport::BASKETBALL || g.last_play.empty())
    return false;
  const uint8_t side = g.play_team == 0 ? 0 : g.play_team == g.team_id ? 1 : g.play_team == g.opp_id ? 2 : 0;
  if (side == 0)
    return false;
  std::string text = ::esphome::gameday::panel_text(basketball_tidy_play(g, g.last_play));
  while (!text.empty() && text.back() == ' ')
    text.pop_back();  // the NBA's "shot clock turnover "
  std::string low = text;
  for (char &ch : low)
    ch = (char) tolower((unsigned char) ch);
  std::string who, what, a, b, c, full_name;
  bool block_by_other = false;
  size_t at;
  p.kind = PlayKind::OTHER;
  if (g.play_value > 0 && (text.rfind("makes ", 0) == 0 || (at = text.find(" makes ")) != std::string::npos)) {
    at = text.rfind("makes ", 0) == 0 ? 0 : text.find(" makes ");
    // "team makes 24-foot three point jumper" until ESPN has the player:
    // basketball_tidy_play made it the abbreviation.
    const std::string full = text.substr(0, at);
    who = full == g.team_abbr || full == g.opp_abbr ? "" : play_surname(full);
    if (!who.empty())
      full_name = full;
    const std::string shot = text.substr(at + (at == 0 ? 6 : 7));
    what = detail::shot_kind(shot, g.play_value);
    p.basket = true;
    p.kind = PlayKind::BASKET;
    if (what == "free throw") {
      p.kind = PlayKind::FREE_THROW;
      detail::free_throw_number(shot, p.shot, p.of);
      a = detail::free_throw_words(who, true, p.shot, p.of);
    }
    // "25-foot three point jumper"; a shot at the rim isn't worth its feet.
    const size_t foot = shot.find("-foot");
    const int feet = foot != std::string::npos ? atoi(shot.c_str()) : 0;
    const bool rim = play_has(what, "layup") || play_has(what, "dunk") || play_has(what, "tip-in") || play_has(what, "alley-oop");
    // "(Diego Roman assists)"
    std::string assist;
    const size_t open = shot.rfind('('), verb = shot.rfind(" assists)");
    if (open != std::string::npos && verb != std::string::npos && verb > open)
      assist = play_surname(shot.substr(open + 1, verb - open - 1));
    if (what != "free throw" && feet >= 8 && feet < 100 && !rim) {
      const std::string n = std::to_string(feet);
      a = who.empty() ? "From " + n + " feet" : who + " from " + n + " feet";
      if (!who.empty())
        b = who + ", " + n + " feet";
    } else if (!who.empty() && !assist.empty()) {
      a = who + ", " + assist + " assist";
    }
    c = who;
  } else if (text.rfind("misses ", 0) == 0 || text.find(" misses ") != std::string::npos) {
    // "Jace Wright misses layup", "team misses free throw 1 of 2". College
    // sends a miss with the points it was worth, so the words decide.
    at = text.rfind("misses ", 0) == 0 ? 0 : text.find(" misses ");
    const std::string full = text.substr(0, at);
    who = full == g.team_abbr || full == g.opp_abbr ? "" : play_surname(full);
    if (!who.empty())
      full_name = full;
    const std::string shot = text.substr(at + (at == 0 ? 7 : 8));
    std::string kind = detail::shot_kind(shot, 0);
    if (kind == "free throw") {
      what = "free throw";
      p.kind = PlayKind::FREE_THROW;
      detail::free_throw_number(shot, p.shot, p.of);
      a = detail::free_throw_words(who, false, p.shot, p.of);
    } else {
      what = "miss";
      p.kind = PlayKind::MISS;
      if (kind == "basket")
        kind = "shot";
      // "team misses shot" until ESPN has the player and the shot: nothing
      // to say yet, and the play before it stays up.
      a = !who.empty() ? who + " " + kind : kind == "shot" ? "" : kind;
      if (who.empty() && !a.empty())
        a[0] = (char) toupper((unsigned char) a[0]);
    }
    c = who;
  } else if (ends_with(text, " Steal.")) {
    what = "steal";
    c = who = play_surname(text.substr(0, text.size() - 7));
  } else if (const size_t mid = text.find(" blocks "); mid != std::string::npos && mid > 0) {
    // The NBA's and WNBA's: "Peyton Watson blocks Josh Giddey's driving
    // dunk", sent as the shooter's own play. The block is the other side's.
    what = "block";
    c = who = play_surname(text.substr(0, mid));
    block_by_other = true;
    // "Watson on Giddey": "Bryce McGowens 's" has a space before the 's.
    size_t end = text.find("'s ", mid + 8);
    while (end != std::string::npos && end > mid + 8 && text[end - 1] == ' ')
      end--;
    const std::string shooter = end == std::string::npos ? "" : play_surname(text.substr(mid + 8, end - mid - 8));
    if (!who.empty() && !shooter.empty())
      a = who + " on " + shooter;
  } else if (ends_with(text, " Block.")) {
    what = "block";
    c = who = play_surname(text.substr(0, text.size() - 7));
  } else if (play_has(g.play_type, "Turnover") || ends_with(text, " turnover")) {
    // "Jaden Kempson bad pass turnover", "USA shot clock turnover", the
    // NBA's "Cooper Flagg bad pass (Christian Braun steals)".
    static const char *const kHow[] = {"bad pass",      "traveling",        "lost ball", "offensive foul",
                                       "double dribble", "shot clock",       "3 second",  "5 second",
                                       "8 second",      "10 second",        "backcourt", "palming",
                                       "carrying",      "out of bounds"};
    // A space first, so the NBA's nameless "shot clock turnover" reads too.
    std::string body = " " + text.substr(0, text.find(" ("));
    if (ends_with(body, " turnover"))
      body.resize(body.size() - 9);
    size_t cut = std::string::npos;
    const char *how = "";
    for (const char *h : kHow) {
      const size_t i = body.find(std::string(" ") + h);
      if (i != std::string::npos && i < cut) {
        cut = i;
        how = h;
      }
    }
    // "out of bounds bad pass" is a bad pass.
    if (strcmp(how, "out of bounds") == 0 && play_has(body, "bad pass"))
      how = "bad pass";
    // Without a known way there is only a name, and only when ESPN's text is
    // a name and "turnover".
    if (cut == std::string::npos && !ends_with(text, " turnover"))
      return false;
    const std::string full = cut == std::string::npos ? body.substr(1) : body.substr(1, cut > 0 ? cut - 1 : 0);
    what = "turnover";
    if (full.empty() || full == g.team_abbr || full == g.opp_abbr) {  // the team's own (basketball_tidy_play)
      c = how;
      if (!c.empty())
        c[0] = (char) toupper((unsigned char) c[0]);
    } else {
      who = play_surname(full);
      a = *how != '\0' && !who.empty() ? who + " " + how : "";
      c = who;
    }
  } else if (const size_t reb = low.find("rebound"); reb != std::string::npos) {
    // "Jaxon Blair Defensive Rebound.", the NBA's "Jalen Duren defensive
    // rebound" and "Pelicans offensive team rebound". A rebound after the
    // whistle (a missed first free throw) is nobody's.
    if (play_has(g.play_type, "Dead Ball") || play_has(low, "dead ball") || play_has(low, "deadball"))
      return false;
    const bool own = play_has(low, "offensive");
    // ESPN names the player beside the play; a team rebound has none.
    size_t cut = std::min(low.find(" offensive"), low.find(" defensive"));
    cut = std::min(cut, low.find(" rebound"));
    const std::string full = cut == std::string::npos ? "" : text.substr(0, cut);
    const bool team = g.play_athlete.empty() || play_has(low, "team rebound") || full == g.team_abbr || full == g.opp_abbr;
    what = "rebound";
    p.kind = PlayKind::REBOUND;
    who = team ? "" : play_surname(full);
    if (who.empty()) {
      c = own ? "Team, offensive" : "Team";
    } else {
      a = own ? who + ", offensive" : "";
      c = who;
    }
  } else if (const size_t foul = low.find(" foul"); low.rfind("foul on ", 0) == 0 || foul != std::string::npos) {
    // College's "Foul on Jaxon Blair." and "Technical Foul on ...", the
    // NBA's "Jalen Duren shooting foul".
    std::string full;
    const char *kind = "";
    if (low.rfind("foul on ", 0) == 0) {
      full = text.substr(8);
    } else if (low.rfind("technical foul on ", 0) == 0) {
      full = text.substr(18);
      kind = "technical";
    } else {
      full = text.substr(0, foul);
      if (!detail::foul_kind(full, kind))
        return false;
    }
    // The sentence's full stop, not the one in "Baker Jr." (the tidying
    // left the two as one).
    if (!full.empty() && full.back() == '.' && !ends_with(full, " Jr.") && !ends_with(full, " Sr."))
      full.pop_back();
    what = "foul";
    p.kind = PlayKind::FOUL;
    who = full == g.team_abbr || full == g.opp_abbr ? "" : play_surname(full);
    if (who.empty()) {
      c = *kind != '\0' ? kind : "Team";
      c[0] = (char) toupper((unsigned char) c[0]);
    } else {
      a = *kind != '\0' ? who + ", " + kind : "";
      c = who;
    }
  } else {
    return false;
  }
  p.side = block_by_other ? (uint8_t) (3 - side) : side;
  snprintf(p.what, sizeof(p.what), "%s", what.c_str());
  if (who.size() < sizeof(p.who))
    memcpy(p.who, who.c_str(), who.size() + 1);
  uint32_t h = 2166136261u;
  for (char ch : full_name)
    h = (h ^ (uint8_t) ch) * 16777619u;
  p.who_id = full_name.empty() ? 0 : h;
  fit_row(p.detail, a, b, c);
  return true;
}

// The side whose shot the last play tells of, 0 for none: the one that shot
// it, or the other way round for a defensive rebound or a block. `shot` is
// whether the play is the shot itself.
inline int play_shooter(const GameSnapshot &g, bool &shot) {
  shot = false;
  const int side = g.play_team == 0 ? 0 : g.play_team == g.team_id ? 1 : g.play_team == g.opp_id ? 2 : 0;
  if (side == 0)
    return 0;
  const std::string &t = g.last_play;
  if (detail::play_has(t, "makes ") || detail::play_has(t, "misses ") || detail::play_has(t, "missed ") ||
      detail::play_has(t, " blocks ")) {
    shot = true;
    return side;
  }
  if (detail::play_has(t, " Block.") || detail::play_has(t, "efensive Rebound") || detail::play_has(t, "efensive rebound"))
    return 3 - side;
  if (detail::play_has(t, "ffensive Rebound") || detail::play_has(t, "ffensive rebound"))
    return side;
  return 0;
}

}  // namespace espn
