// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What Showing (the page select) has up, for what the panel reads and tells
// Home Assistant. On the Scoreboard the panel follows its games. On a page
// somebody picked (Clock, Effects, a Smart board or Flights picked under
// Showing) it reads nothing from ESPN and sends Home Assistant nothing about
// games until the Scoreboard is back, except a picked Weather page, which
// reads the owner's games the way a dark screen does, and every minute while
// one is live, for its bottom row's score. A page After the game put up
// between games, or one of the owner's rotation (rotation.h), keeps the reads
// that bring the scoreboard back for the next game, and still sends Home
// Assistant nothing.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

namespace espn {

enum class Showing : uint8_t { BOARD, AUTO, PICKED };

// page is the select's option ("Scoreboard", "Clock", "Effects", "Smart
// board", "Flights", "Weather"); null or empty before the page manager has
// published one, which counts as the Scoreboard. fx_ours: the panel put the
// Effects page up for After the game. sb_pinned, fl_pinned and wx_pinned:
// somebody picked the Smart board, Flights or Weather under Showing.
// rotating: the owner's rotation (rotation.h) puts the pages up, so none of
// them is a pick: the reads that see the next game coming go on.
inline Showing showing_now(const char *page, bool fx_ours, bool sb_pinned, bool fl_pinned, bool wx_pinned = false,
                           bool rotating = false) {
  if (page == nullptr || *page == '\0' || strcmp(page, "Scoreboard") == 0)
    return Showing::BOARD;
  if (rotating)
    return Showing::AUTO;
  if (strcmp(page, "Effects") == 0 && fx_ours)
    return Showing::AUTO;
  if (strcmp(page, "Smart board") == 0 && !sb_pinned)
    return Showing::AUTO;
  if (strcmp(page, "Flights") == 0 && !fl_pinned)
    return Showing::AUTO;
  if (strcmp(page, "Weather") == 0 && !wx_pinned)
    return Showing::AUTO;
  return Showing::PICKED;
}

inline const char *showing_word(Showing s) {
  return s == Showing::BOARD ? "the Scoreboard" : s == Showing::AUTO ? "a page the panel put up" : "a picked page";
}

// Somebody has the panel on something other than their teams' games, for
// WakeInputs::away (wake.h). A picked Weather page counts here, though
// OwnerGames leaves it out because it still reads the games.
inline bool picked_away(Showing s, bool teams_mode) { return s == Showing::PICKED || !teams_mode; }

// Away from the Scoreboard (a dark screen or a picked page) with the game the
// board follows live: one read of it a minute, so the board is current the
// moment it is back.
static const uint32_t kAwayWatchMs = 60u * 1000u;
// Away longer than this with no live game, the board starts over instead.
static const uint32_t kAwayResumeMs = 60u * 60u * 1000u;

// Back on the Scoreboard (lit again, or from a picked page) after away_ms:
// true keeps the board and its game and reads it now; false starts over as
// a team change does. A game that was live keeps the board however long it
// was away: the read now says whether it still is.
inline bool board_resumes(uint32_t away_ms, bool live) { return live || away_ms < kAwayResumeMs; }

// Whether the board's next read, set for next_ms (millis()), is due. A picked
// page or a dark screen can leave a due read untaken for weeks, and a signed
// compare calls a time more than 24.8 days old one still to come: back on the
// Scoreboard, the panel then read nothing for up to 24.8 days. So a due read
// moves up to now each time it is asked about and stays due until it is taken.
inline bool board_read_due(uint32_t now, uint32_t &next_ms) {
  if ((int32_t) (now - next_ms) < 0)
    return false;
  next_ms = now;
  return true;
}

// A dark screen reads only what could light it again: Wake, when on, before a
// game of the owner's. How long between those reads, in ms; 0 for never, with
// Wake off. Off for the night has its own rule (night_dark_read_due). kick is
// the owner's next start (0 when none is known), lead_min the wake lead. Near
// the start, a minute, so a game that goes live lights the screen within one;
// on a game day an hour, so a moved start is caught; otherwise 6 hours.
inline uint32_t standby_every_ms(bool wake_on, int64_t now, int64_t kick, int lead_min) {
  if (!wake_on)
    return 0;
  const int64_t lead_s = ((int64_t) (lead_min > 15 ? lead_min : 15) + 5) * 60;
  if (kick > 0 && now >= kick - lead_s)
    return 60u * 1000u;
  if (kick > 0 && kick - now < 24 * 3600)
    return 3600u * 1000u;
  return 6u * 3600u * 1000u;
}

// Whether a dark screen reads now: every_ms is standby_every_ms's wait and
// waited_ms the time since its last read. owed: a read that can name the
// owner's next start is still to come. Each read is one request, so without
// it the next favorite, or the card after Live games' scan, would wait out
// the whole six hours and lose its turn to the first one again.
static const uint32_t kStandbyOwedMs = 60u * 1000u;
inline bool standby_read_due(uint32_t every_ms, uint32_t waited_ms, bool owed) {
  return every_ms != 0 && (waited_ms >= every_ms || (owed && waited_ms >= kStandbyOwedMs));
}

// Off for the night, no game lights the screen before the end time, and the
// board reads everything then (board_resumes). So the only reads are the
// board's own live game (kAwayWatchMs) and, in Live games, the scan after it:
// the last scan had the owner's game on, and until a new one doesn't,
// owner_live stays true and After the game never starts its wait.
inline bool night_dark_read_due(bool owner_live, bool board_live, uint32_t waited_ms) {
  return owner_live && !board_live && waited_ms >= kStandbyOwedMs;
}

// Live games, dark: a scan that found only other teams' games leaves the
// board on the owner's team, whose card has the start that lights the screen.
// board_live: the board follows a game that is still on, which stays.
// part: leagues of this scan are still to be read.
inline bool dark_scan_shows_team(bool dark, bool has_team, bool board_live, bool owner_live, bool part) {
  return dark && has_team && !board_live && !owner_live && !part;
}

// A picked Weather page's reads of the owner's games, for its bottom row's
// score: every minute while one is live, else as a dark screen with Wake on
// reads them (standby_every_ms), so a game shows within a minute or so of
// its start.
inline uint32_t weather_watch_every_ms(bool owner_live, int64_t now, int64_t kick, int lead_min) {
  if (owner_live)
    return 60u * 1000u;
  return standby_every_ms(true, now, kick, lead_min);
}

// Whether that read is due: `every` (weather_watch_every_ms) after the last
// one, read_ms, so a page put up or back after a restart with nothing read
// lately reads at once. One that failed is tried again a minute after the
// last try, tried_ms, however long `every` is. 0 is never, for both times.
// owed: a favorite's game is still to be read, which waits the same minute
// (each read is one favorite, as standby_read_due).
inline bool weather_watch_due(uint32_t now, uint32_t tried_ms, uint32_t read_ms, bool failed, uint32_t every,
                              bool owed) {
  return (tried_ms == 0 || now - tried_ms >= 60u * 1000u) &&
         (failed || owed || read_ms == 0 || now - read_ms >= every);
}

// The second line under "Looking for" while the first scoreboard loads: at
// start-up, after a team change, and back on the Scoreboard from a picked
// page. live_word is the Live games league ("NFL ", "college ", "" for
// several); team is the one favorite the board can show, or null.
inline std::string looking_for(bool live_mode, const std::string &live_word, const char *team) {
  if (live_mode)
    return "live " + live_word + "games";
  if (team != nullptr && *team != '\0')
    return team;
  return "your teams";
}

}  // namespace espn
