// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Champions card: after the College Football Playoff National
// Championship or the Super Bowl goes final, the winner's logo, what they
// won, the final score and the road there, a row for each playoff game. It
// opens on the team's color, confetti falls in the team's two colors, and it
// takes turns over the board between games until kTourneyLinger after the
// title game, as the tournament row's finals do.
//
// Pure, with no ESPHome includes, so the host tests read recorded schedules
// and draw frames (tests/test_champ_card.cpp). Whole numbers only, and
// nothing allocates while it draws.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "games_canvas.h"
#include "leagues.h"
#include "tourney.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// The most games a champion plays: a CFP first round or a wild card, two
// more rounds and the title game.
constexpr uint8_t kChampGames = 4;
constexpr uint32_t kChampEveryMs = 2u * 60 * 1000;       // from one turn's end to the next
constexpr uint32_t kChampRoadWaitMs = 45u * 1000;        // how long the first turn waits for the road
constexpr uint32_t kChampRetryMs = 5u * 60 * 1000;       // after a road read that failed
constexpr uint32_t kChampFrameMs = 50;
constexpr uint32_t kChampOpenMs = 560;  // the team's color, fading behind the word
constexpr uint32_t kChampUpMs = 20u * 1000;
constexpr int kChampWide = 128;  // from here up the road is rows or columns, not a ticker

struct ChampGame {
  char round[7]{};  // "Rose", "WC", at most six letters: a column on 128x128
  char opp[6]{};
  uint32_t opp_id{0};
  uint32_t rgb{0};  // the opponent's color, 0 for not known
  int16_t us{0}, them{0};
  int64_t at{0};  // kickoff
};

// A title game that went final, the winner's side as "us".
struct Champ {
  uint8_t tourney{0};  // tourney.h: 1 the CFP, 2 the NFL playoffs, 0 for none
  int64_t kickoff{0};
  uint32_t id{0};
  char abbr[6]{};
  uint32_t rgb{0}, alt{0};
  // The road, oldest first. The title game is the last; the ones before it
  // come from the winner's postseason schedule.
  ChampGame game[kChampGames];
  uint8_t n{0};
  bool road{false};  // the schedule has been read
  const ChampGame &title() const { return this->game[this->n - 1]; }
};

inline void champ_copy(char *out, size_t size, const char *s) {
  strncpy(out, s, size - 1);
  out[size - 1] = '\0';
}

inline League champ_league(uint8_t tourney) { return tourney == 2 ? League::NFL : League::NCAA; }

// The champion a final makes, tourney 0 when it isn't a title game played to
// the end with a winner.
inline Champ champ_from_final(const GameSnapshot &g) {
  Champ c;
  const uint8_t t = g.sport == Sport::FOOTBALL ? tourney_title_named(g.game_name) : 0;
  if (t == 0 || !g.valid || g.state != GameState::POST || !g.completed || g.team_score == g.opp_score)
    return c;
  const bool ours = g.team_score > g.opp_score;
  c.tourney = t;
  c.kickoff = g.kickoff_epoch;
  c.id = ours ? g.team_id : g.opp_id;
  champ_copy(c.abbr, sizeof(c.abbr), (ours ? g.team_abbr : g.opp_abbr).c_str());
  c.rgb = parse_color(ours ? g.team_color : g.opp_color);
  c.alt = ours ? g.team_alt : g.opp_alt;
  c.n = 1;
  ChampGame &title = c.game[0];
  champ_copy(title.round, sizeof(title.round), t == 2 ? "SB" : "Title");
  champ_copy(title.opp, sizeof(title.opp), (ours ? g.opp_abbr : g.team_abbr).c_str());
  title.opp_id = ours ? g.opp_id : g.team_id;
  title.rgb = parse_color(ours ? g.opp_color : g.team_color);
  title.us = (int16_t) (ours ? g.team_score : g.opp_score);
  title.them = (int16_t) (ours ? g.opp_score : g.team_score);
  title.at = g.kickoff_epoch;
  return c;
}

// The same title, so a second look at its final doesn't start over.
inline bool champ_same(const Champ &a, const Champ &b) {
  return a.tourney == b.tourney && a.kickoff == b.kickoff && a.id == b.id;
}

// The title game's score from a later look at the same final: ESPN corrects one
// now and then.
inline void champ_rescore(Champ &c, const Champ &from) {
  c.game[c.n - 1].us = from.title().us;
  c.game[c.n - 1].them = from.title().them;
}

// Still up at now: from the final until kTourneyLinger after its kickoff.
inline bool champ_on(const Champ &c, int64_t now) {
  return c.tourney != 0 && now >= c.kickoff && now < c.kickoff + kTourneyLinger;
}

// A round in at most six letters, from ESPN's headline: the bowl's name for a
// CFP game at one ("Rose", "Peach"), "1st Rd" for a campus game, "WC", "Div",
// "NFC" and "AFC" in the NFL. "Rd" and a number for one it can't name.
inline void champ_round(const std::string &headline, uint8_t number, char (&out)[7]) {
  const std::string s = short_game_name(headline);
  const size_t bowl = s.find(" Bowl");
  if (s.find("First Round") != std::string::npos)
    champ_copy(out, sizeof(out), "1st Rd");
  else if (s.find("Wild Card") != std::string::npos)
    champ_copy(out, sizeof(out), "WC");
  else if (s.find("Divisional") != std::string::npos)
    champ_copy(out, sizeof(out), "Div");
  else if (starts_with(s, "NFC ") || starts_with(s, "AFC "))
    champ_copy(out, sizeof(out), s.substr(0, 3).c_str());
  else if (bowl != std::string::npos && bowl > 0 && bowl <= 6)
    champ_copy(out, sizeof(out), s.substr(0, bowl).c_str());
  else
    snprintf(out, sizeof(out), "Rd %u", (unsigned) (number % 10));
}

// A game before the title into the road, which keeps the latest ones in
// order with the title last.
inline void champ_add(Champ &c, const ChampGame &g) {
  uint8_t i = 0;
  while (i + 1 < c.n && c.game[i].at < g.at)
    i++;
  if (c.n == kChampGames) {
    if (i == 0)
      return;  // older than every one kept
    i--;
    for (uint8_t k = 0; k < i; k++)
      c.game[k] = c.game[k + 1];
  } else {
    for (uint8_t k = c.n; k > i; k--)
      c.game[k] = c.game[k - 1];
    c.n++;
  }
  c.game[i] = g;
}

// ---- The picture -----------------------------------------------------------

// "Rose W 38-3 ALA   Peach W 56-22 ORE   Title W 27-21 MIA", on one module.
constexpr size_t kChampLine = 128;
inline void champ_road_line(const Champ &c, char (&out)[kChampLine]) {
  size_t at = 0;
  out[0] = '\0';
  for (uint8_t i = 0; i < c.n && at < sizeof(out); i++) {
    const ChampGame &g = c.game[i];
    const int k = snprintf(out + at, sizeof(out) - at, "%s%s W %d-%d %s", i == 0 ? "" : "     ", g.round, g.us, g.them,
                           g.opp);
    at += k > 0 ? (size_t) k : 0;
  }
}

// How long a turn stays up: on one module, until the road has rolled past.
inline uint32_t champ_up_ms(const Champ &c, bool wide) {
  if (wide || !c.road)
    return kChampUpMs;
  char line[kChampLine];
  champ_road_line(c, line);
  return kChampOpenMs + (uint32_t) (games_text_w(line, GamesFont::F8) + 68) * kChampFrameMs;
}

struct ChampLook {
  uint32_t us, second, them;
};
inline ChampLook champ_look(const Champ &c) {
  ChampLook k;
  k.us = games_lift(c.rgb, c.alt, 224);
  // The second color, white for a team without one the panel can show
  k.second = games_peak(c.alt) > 60 && c.alt != c.rgb ? games_lift(c.alt, 0, 224) : kGamesWhite;
  // The loser at half brightness; a navy that dark can't be read, so grey
  k.them = games_dim(games_lift(c.title().rgb, 0, 224), 128);
  if (games_peak(k.them) < 100)
    k.them = kGamesGrey;
  return k;
}

inline uint32_t champ_hash(uint32_t v) {
  v ^= v >> 16;
  v *= 0x45D9F3Bu;
  v ^= v >> 13;
  v *= 0x45D9F3Bu;
  return v ^ v >> 16;
}

// Flakes in the team's two colors and gold, falling behind everything: one
// lights only where it and the pixels around it are black.
inline void champ_confetti(GamesCanvas &c, const ChampLook &look, uint32_t step) {
  static const int8_t kSway[8] = {0, 1, 1, 1, 0, -1, -1, -1};
  const int flakes = c.w * c.h / (c.w >= 128 ? 190 : 158);
  const uint32_t colors[3] = {look.us, look.second, kGamesGold};
  for (int i = 0; i < flakes; i++) {
    const uint32_t a = champ_hash((uint32_t) i + 1), b = champ_hash(a);
    const int x = (int) (a % (uint32_t) c.w) + kSway[(step / 5 + b) & 7];
    const uint32_t fall = (90 + (b >> 8) % 192) * step >> 8;  // 0.35 to 1.1 px a frame
    const int y = (int) (((a >> 16) + fall) % (uint32_t) (c.h + 4)) - 2;
    bool black = true;
    for (int d = 0; d < 9 && black; d++)
      black = c.get(x + d % 3 - 1, y + d / 3 - 1) == 0;
    if (black)
      c.put(x, y, colors[i % 3]);
  }
}

// Text that starts at x
inline void champ_text(GamesCanvas &c, int x, int y, const char *s, uint32_t rgb, GamesFont f = GamesFont::F8) {
  games_text(c, x + games_text_w(s, f) / 2, y, s, rgb, f);
}

// "IU 27  MIA 21" centered on cx, the loser dimmed. "IU 27-21" where both
// names don't fit.
inline void champ_score(GamesCanvas &c, const Champ &ch, const ChampLook &look, int cx, int y, int room) {
  const ChampGame &t = ch.title();
  char us[24], them[16];
  const int gap = room >= 90 ? 8 : 4;
  snprintf(us, sizeof(us), "%s %d", ch.abbr, t.us);
  snprintf(them, sizeof(them), "%s %d", t.opp, t.them);
  int w = games_text_w(us, GamesFont::F8) + gap + games_text_w(them, GamesFont::F8);
  if (w > room) {
    snprintf(us, sizeof(us), "%s %d-%d", ch.abbr, t.us, t.them);
    games_text(c, cx, y, us, look.us, GamesFont::F8);
    return;
  }
  const int x = cx - w / 2;
  champ_text(c, x, y, us, look.us);
  champ_text(c, x + games_text_w(us, GamesFont::F8) + gap, y, them, look.them);
}

// A favorite in the title game's league, and whether what plays now has it in:
// a playlist without it shows nothing about it between games.
struct ChampFan {
  uint32_t id;
  bool playing;
};

// Whether a panel gets the card: the champion is a favorite that plays, or the
// tournament's row plays (row) and the team that lost is no favorite.
inline bool champ_for(const Champ &c, const ChampFan *fans, size_t n, bool row) {
  bool lost = false;
  for (size_t i = 0; i < n; i++) {
    if (fans[i].id == c.id && fans[i].playing)
      return true;
    lost = lost || fans[i].id == c.title().opp_id;
  }
  return row && !lost;
}

// The card ms into its turn. logo[0] is the winner's and logo[1 + i] game i's
// opponent's, px null for one that isn't here yet. party: the opening and the
// confetti (Celebrations on Full).
inline void champ_draw(GamesCanvas &c, const Champ &ch, uint32_t ms, const SpotPic (&logo)[1 + kChampGames],
                       bool party) {
  c.fill(0, 0, c.w, c.h, 0);
  if (ch.n == 0)
    return;
  const bool wide = c.w >= kChampWide, tall = wide && c.h >= 128;
  const ChampLook look = champ_look(ch);
  if (party) {
    if (ms < kChampOpenMs) {
      const int k = (int) (ms / 70);
      c.fill(0, 0, c.w, c.h, games_dim(look.us, 256 - k * 256 / 6));
      games_text(c, c.w / 2, tall ? 56 : wide ? 24 : 26, wide ? "CHAMPIONS" : "CHAMPS", k > 1 ? kGamesGold : kGamesWhite,
                 wide ? GamesFont::F16 : GamesFont::F12, GAMES_SHADOW);
      return;
    }
    ms -= kChampOpenMs;
  }
  const uint32_t step = ms / kChampFrameMs;
  const char *what = ch.tourney == 2 ? "SUPER BOWL" : "NATIONAL";
  SpotSide us;
  champ_copy(us.abbr, sizeof(us.abbr), ch.abbr);
  us.pic = logo[0];
  char s[24];
  if (tall) {
    games_logo(c, 32, 0, us, 64);
    snprintf(s, sizeof(s), "%s CHAMPIONS", what);
    games_text(c, 64, 65, s, kGamesGold, GamesFont::F12);
    champ_score(c, ch, look, 64, 79, c.w);
    // A column for each game, the next one 700 ms after the last. Four fill
    // the screen, so theirs leave off the W.
    const int cell = ch.n > 3 ? 32 : 42, x0 = 64 - (ch.n - 1) * cell / 2;
    for (int i = 0; ch.road && i < ch.n && step >= (uint32_t) i * 14; i++) {
      const ChampGame &g = ch.game[i];
      const int cx = x0 + i * cell;
      SpotSide opp;
      champ_copy(opp.abbr, sizeof(opp.abbr), g.opp);
      opp.pic = logo[1 + i];
      games_logo(c, cx - 8, 92, opp, 16);
      games_text(c, cx, 110, g.round, kGamesGrey, GamesFont::F8);
      snprintf(s, sizeof(s), ch.n > 3 ? "%d-%d" : "W %d-%d", g.us, g.them);
      games_text(c, cx, 119, s, kGamesWhite, GamesFont::F8);
    }
  } else if (wide) {
    games_logo(c, 2, 2, us, 32);
    games_text(c, 82, 3, what, kGamesGold, GamesFont::F12);
    games_text(c, 82, 15, "CHAMPIONS", kGamesGold, GamesFont::F12);
    champ_score(c, ch, look, 82, 28, 90);
    // Three rows fit. A team that played four leaves the title game out: its
    // score is the line above them.
    const int rows = ch.n > 3 ? 3 : ch.n;
    for (int i = 0; ch.road && i < rows && step >= (uint32_t) i * 15; i++) {
      const ChampGame &g = ch.game[i];
      const int in = (int) (step - (uint32_t) i * 15), dx = in < 6 ? 60 - in * 10 : 0, y = 38 + i * 9;
      champ_text(c, 6 + dx, y, g.round, kGamesGrey);
      snprintf(s, sizeof(s), "W %d-%d", g.us, g.them);
      champ_text(c, 40 + dx, y, s, kGamesWhite);
      champ_text(c, 84 + dx, y, g.opp, g.rgb != 0 ? games_lift(g.rgb, 0, 224) : kGamesSoft);
    }
  } else {
    games_logo(c, 16, 0, us, 32);
    games_text(c, 32, 33, ch.tourney == 2 ? "SB CHAMPIONS" : "CHAMPIONS", kGamesGold, GamesFont::F8);
    champ_score(c, ch, look, 32, 43, 64);
    if (ch.road) {
      char line[kChampLine];
      champ_road_line(ch, line);
      champ_text(c, 64 - (int) step, 56, line, kGamesWhite);
    }
  }
  if (party)
    champ_confetti(c, look, step);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
