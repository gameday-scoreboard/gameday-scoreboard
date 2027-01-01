// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Two or four games on one screen: which games are up and where, and when
// each is read. The component (games_page.cpp) lists the games there are and
// hands in each read; game_tiles.h picks among them, and this keeps the
// screen steady: a new game goes up once it has been read, the one it
// replaces staying until then, and the big place changes hands in a trade.
//
// Pure, with no ESPHome includes, so the host tests compile it directly
// (tests/test_games_feed.cpp). It lives in PSRAM, and nothing here allocates.
#pragma once

#include <array>
#include <cstdint>

#include "celebrate.h"
#include "games_board.h"
#include "live_sports.h"

namespace espn {

// Games it chooses among: a college Saturday has sixty, and more than this
// keeps the ones most worth a place (add).
constexpr size_t kGamesCandMax = 48;
// Games it keeps a read of: the ones on the screen and the ones coming.
constexpr size_t kGamesPool = 8;
// How often a live game is read: the big one, and the rest. The board's own
// game is read by the board.
constexpr uint32_t kGamesHotMs = 10u * 1000, kGamesLiveMs = 20u * 1000;
constexpr uint32_t kGamesSoonMs = 60u * 1000, kGamesLaterMs = 5u * 60 * 1000;
constexpr uint32_t kGamesFailMs = 15u * 1000;
// A score after a longer gap than this between two reads is old news.
constexpr uint32_t kGamesFreshMs = 90u * 1000;
// A live game whose last good read is this old leaves the screen, since
// nothing there says how old a score is. About the third miss in a row, when
// the board's ticker starts to say "no update for".
constexpr uint32_t kGamesStaleMs = 3u * 60 * 1000;
// A live game up whose last good read is this old has the next live game read
// too, so that one is ready to stand in for it at kGamesStaleMs.
constexpr uint32_t kGamesSpareMs = 90u * 1000;
// A row's own show plays this far before its game takes the big place.
constexpr uint32_t kGamesTradeMs = 2300;

// How many games the panel shows at once: 1, 2 or 4.
inline uint8_t games_at_once(int v) { return v == 2 || v == 4 ? (uint8_t) v : 1; }

// How two or four games are drawn, saved and sent by number.
enum class GamesLook : uint8_t {
  HOT_SEAT = 0,     // one big, the rest in rows (games_board.h)
  COLOR_WALL = 1,   // even places in the teams' colors (games_wall.h)
  EVERY_FIELD = 2,  // even places over what each is played on (games_field.h)
};
inline GamesLook games_look(int v) { return v >= 0 && v < kGamesLooks ? (GamesLook) v : GamesLook::HOT_SEAT; }
static_assert((int) GamesLook::EVERY_FIELD + 1 == kGamesLooks, "a look per number");

struct GamesCand {
  TileGame t;
  uint8_t league{0};
  uint32_t away_id{0}, home_id{0};
  const char *comp{nullptr};  // the cup it is in (Schedule::comp_slug), null for the league
};

// A game it has read, or is about to.
struct GamesRead {
  GamesCand c;
  Spot spot;
  bool ok{false};          // spot is a read of it, and not an old one (kGamesStaleMs)
  bool won{false};         // its win was seen, here or on the board, so it isn't celebrated again
  uint8_t fails{0};        // reads failed in a row
  uint32_t read_ms{0};     // the last try
  uint32_t good_ms{0};     // the last read that worked, 0 for none
  uint32_t scored_ms{0};   // the last score seen, 0 for none
  uint32_t final_ms{0};    // when it was seen to end, 0 if it was over at its first read
  uint8_t top_set{0};      // volleyball: the last set a read of it was in
  uint32_t left_ms{0};     // when Live games' list lost it while it was up (add_left), 0 for not
  std::array<CelebScoreHold::Held, 2> back;  // a score ESPN took back, by side, so its return isn't a new one
  char logo[2][160]{};     // the two logos' addresses, made at the first read
};

// Whether the board's copy of its own game can stand for the feed's read: a
// live score isn't an old one. age_ms: since that game was read, not since the
// board's last read of any. Alternate puts a favorite's game up as it was last
// read, which can be long ago when only that game's reads fail.
inline bool games_board_read_counts(bool live, uint32_t age_ms) { return !live || age_ms < kGamesStaleMs; }

struct GamesFeed {
  std::array<GamesCand, kGamesCandMax> cand;
  size_t cands{0};
  std::array<GamesRead, kGamesPool> pool;
  std::array<uint32_t, kTilesMax> want{};  // the games picked, by event
  // The next live games in line, read to stand in for picked ones that can't
  // be read. One is on the screen only while the game it stands in for is off.
  std::array<uint32_t, kTilesMax> spare{};
  // The games on the screen by place, the big one first, and before the last
  // trade.
  std::array<uint32_t, kTilesMax> place{};
  std::array<uint32_t, kTilesMax> was{};
  uint8_t n{0};
  bool up{false};         // enough is on for the page
  bool traded{false};     // `was` holds a board
  uint32_t traded_ms{0};  // when
  uint32_t big_ms{0};     // when the big place last changed hands

  const GamesRead *find(uint32_t event) const {
    for (const GamesRead &r : this->pool)
      if (event != 0 && r.c.t.event == event)
        return &r;
    return nullptr;
  }
  GamesRead *find(uint32_t event) { return const_cast<GamesRead *>(static_cast<const GamesFeed *>(this)->find(event)); }

  bool wanted(uint32_t event) const { return in_(this->want, event); }
  bool shown(uint32_t event) const { return in_(this->place, event); }

  // A new list of games: clear, then add each. The same game from two lists
  // is one, as far along as either has it.
  void clear() { this->cands = 0; }
  void add(const GamesCand &c) {
    if (c.t.event == 0)
      return;
    for (size_t i = 0; i < this->cands; i++) {
      TileGame &t = this->cand[i].t;
      if (t.event != c.t.event)
        continue;
      t.fav = c.t.fav < t.fav ? c.t.fav : t.fav;
      t.interest = c.t.interest > t.interest ? c.t.interest : t.interest;
      t.state = along_(c.t.state) > along_(t.state) ? c.t.state : t.state;
      return;
    }
    if (this->cands < kGamesCandMax) {
      this->cand[this->cands++] = c;
      return;
    }
    // Full: it goes in ahead of the one least worth a place. The lists come in
    // ESPN's order, so a favorite's game can be the last of them. The games up
    // stay in, as pick_tiles keeps them up.
    size_t last = 0;
    for (size_t i = 1; i < this->cands; i++)
      last = this->ahead_(this->cand[last].t, this->cand[i].t) ? i : last;
    if (this->ahead_(c.t, this->cand[last].t))
      this->cand[last] = c;
  }

  // Picks from the list, `spots` of them, and moves the screen toward it.
  // equal: the places are the same size (games_both_big, or an even look), so
  // no trades.
  void step(uint8_t spots, bool equal, uint32_t now) {
    for (GamesRead &r : this->pool) {
      if (r.ok && r.spot.state == TileState::LIVE && now - r.good_ms >= kGamesStaleMs)
        r.ok = false;  // off the screen until a read of it works
    }
    for (size_t i = 0; i < this->cands; i++)
      this->cand[i].t = this->fresh_(this->cand[i].t, now);
    std::array<TileGame, kGamesCandMax> &all = this->tiles_;
    for (size_t i = 0; i < this->cands; i++)
      all[i] = this->cand[i].t;
    const TilePick pick = pick_tiles(all.data(), this->cands, spots, this->want);
    size_t live = 0, held = 0, off = 0, shaky = 0;
    for (size_t k = 0; k < kTilesMax; k++) {
      this->want[k] = k < pick.n ? all[pick.at[k]].event : 0;
      if (k >= pick.n)
        continue;
      const TileGame &t = all[pick.at[k]];
      const GamesRead *r = this->find(t.event);
      const bool stale = r != nullptr && !r->ok && r->good_ms != 0;
      const bool old = r != nullptr && r->ok && r->spot.state == TileState::LIVE && now - r->good_ms >= kGamesSpareMs;
      live += t.state == TileState::LIVE && !stale ? 1 : 0;
      off += t.state == TileState::LIVE && stale ? 1 : 0;
      shaky += t.state == TileState::LIVE && (stale || old) ? 1 : 0;
      held += t.state == TileState::FINAL && t.ended_s < kTileFinalHoldS ? 1 : 0;
      this->keep_(this->cand[pick.at[k]]);
    }
    // A live game that can't be read gives its place to the next live game,
    // and takes it back with its first read that works. A game standing in
    // whose own reads stop has the one after it read the same way.
    for (uint32_t e : this->spare) {
      const GamesRead *r = this->find(e);
      if (!this->shown(e) || r == nullptr || r->spot.state != TileState::LIVE)
        continue;
      shaky += (r->ok ? now - r->good_ms >= kGamesSpareMs : r->good_ms != 0) ? 1 : 0;
    }
    this->spares_(shaky, now);
    size_t stood = 0;
    for (uint32_t e : this->spare) {  // the ones seat_ puts up
      const GamesRead *r = this->find(e);
      if (stood >= off || !stands_(r))
        continue;
      stood++;
      (r->c.t.state == TileState::FINAL ? held : live)++;
    }
    this->seat_(pick.n, off, now);
    // One game on is the normal board's. A second that just ended stays with
    // it until its final has been seen.
    size_t ready = stood, tried = 0;
    for (size_t k = 0; k < pick.n; k++) {
      const GamesRead *r = this->find(this->want[k]);
      ready += r != nullptr && r->ok ? 1 : 0;
      tried += r != nullptr && r->read_ms != 0 ? 1 : 0;
    }
    const bool enough = live >= 2 || (this->up && live == 1 && held >= 1);
    this->up = spots >= 2 && enough && this->n >= 2 && (this->up || (ready >= 2 && tried == pick.n));
    if (this->n >= 2)
      this->trade_(equal, now);
  }

  // The game to read next, null when none is due. own: the game the board
  // reads itself. tnow: epoch seconds.
  GamesRead *due(uint32_t own, uint32_t now, int64_t tnow) {
    GamesRead *best = nullptr;
    uint32_t most = 0;
    for (GamesRead &r : this->pool) {
      if ((!this->wanted(r.c.t.event) && !in_(this->spare, r.c.t.event)) || r.c.t.event == own)
        continue;
      const uint32_t every = this->every_(r, tnow);
      const uint32_t since = r.read_ms == 0 ? UINT32_MAX : now - r.read_ms;
      if (every == 0 || since < every)
        continue;
      const uint32_t late = r.read_ms == 0 ? UINT32_MAX : since - every;
      if (best == nullptr || late > most) {
        best = &r;
        most = late;
      }
    }
    return best;
  }

  // age_ms: how long ago it was read, for the board's copy. True when this read
  // has the end of a game the last one, not long before, had live.
  bool read_ok(uint32_t event, const Spot &spot, uint32_t now, uint32_t age_ms = 0) {
    GamesRead *r = this->find(event);
    if (r == nullptr || (r->ok && age_ms > now - r->good_ms))
      return false;  // not wanted any more, or it has a newer one
    now = now == 0 ? 1 : now;
    Spot before = r->spot;
    const bool fresh = r->ok && now - r->read_ms < kGamesFreshMs;
    // An older copy from ESPN (1-0, 0-0, 1-0) is not a second goal: before
    // gets the score that was there, as on the one game board. Another set's
    // points (or a final's sets) are no older copy: nothing is held across it.
    // The next set starts at 0-0, whether or not a read showed it, but an older
    // copy of the last set and then this one again is no new start.
    const bool new_set =
        spot.sport == Sport::VOLLEYBALL && before.state != TileState::PRE && spot.set != before.set;
    const bool next_set = new_set && spot.state == TileState::LIVE && spot.set > r->top_set;
    if (spot.sport == Sport::VOLLEYBALL && spot.state == TileState::LIVE && spot.set > r->top_set)
      r->top_set = spot.set;
    for (int s = 0; s < 2; s++) {
      if (!fresh || new_set)
        r->back[s] = {};
      if (new_set) {
        if (next_set)
          before.side[s].score = 0;
        continue;
      }
      before.side[s].score = (int16_t) r->back[s].read(before.side[s].score, spot.side[s].score, now);
    }
    r->spot = spot;
    r->spot.hit = before.hit;
    r->spot.word = before.word;
    // A new volleyball set starts at 0, an older copy has the last set's points,
    // and a final has the sets: none blinks for the point before it.
    if (new_set || (spot.sport == Sport::VOLLEYBALL && before.hit >= 0 &&
                     spot.side[before.hit].score < before.side[before.hit].score))
      r->scored_ms = 0;
    const int side = fresh && (!new_set || next_set) ? spot_scored(before, spot) : -1;
    if (side >= 0) {
      const int points = spot.side[side].score - before.side[side].score;
      const char *word = spot_score_word(spot.sport, points);
#if SPORT_LACROSSE()
      if (spot.two_point_goals && points == 2)
        word = "2-POINT";
#endif
#if LEAGUE_UFL()
      if (r->c.league == (uint8_t) League::UFL) {
        if (points == 4)
          word = "FIELD GOAL";  // from 60 yards or more
        // As read_try: its try from the 8, right after the touchdown
        else if (points == 3 && before.word != nullptr && before.word[0] == 'T' && !strcmp(before.clock, spot.clock))
          word = "3-POINT";
      }
#endif
      // An extra point doesn't cut its touchdown's show short
      if (word[0] != '\0' || r->scored_ms == 0 || now - r->scored_ms >= kGamesShowMs) {
        r->spot.hit = (int8_t) side;
        r->spot.word = word;
        r->scored_ms = now;
      }
    }
    if (spot.state == TileState::FINAL && r->ok && before.state != TileState::FINAL)
      r->final_ms = now;
    r->ok = true;
    r->fails = 0;
    r->read_ms = now;
    r->good_ms = now - age_ms == 0 ? 1 : now - age_ms;
    return fresh && before.state == TileState::LIVE && spot.state == TileState::FINAL;
  }

  void read_failed(uint32_t event, uint32_t now) {
    GamesRead *r = this->find(event);
    if (r == nullptr)
      return;
    r->read_ms = now == 0 ? 1 : now;
    r->fails += r->fails < 255 ? 1 : 0;
  }

  // Live games' list starts over, as when the leagues followed change: a game
  // up now that isn't on the new list didn't end, so add_left must not hold it.
  // The first answer can come before an empty list is seen. What was read is
  // kept, so a game still on is back at once.
  void start_over() {
    this->place = {};
    this->n = 0;
    this->up = this->traded = false;
    this->spare = {};
  }

  // After the adds with favorites: a game on the screen that isn't listed and
  // that followed(cand) says no to was a team or league since taken off. It
  // leaves now, also while the one to take its place can't be read.
  template<typename F> void drop_unfollowed(uint32_t now, F followed) {
    std::array<uint32_t, kTilesMax> next{};
    size_t w = 0;
    for (size_t p = 0; p < this->n; p++) {
      const GamesRead *r = this->find(this->place[p]);
      bool stay = r == nullptr || followed(r->c);
      for (size_t i = 0; i < this->cands && !stay; i++)
        stay = this->cand[i].t.event == this->place[p];
      if (stay)
        next[w++] = this->place[p];
    }
    if (w == this->n)
      return;
    if (next[0] != this->place[0])
      this->big_ms = now;
    this->place = next;
    this->n = (uint8_t) w;
    this->traded = false;
  }

  // After the adds in Live games, whose list has only the games in progress: a
  // game on the screen that the list lost has most likely ended. It is listed
  // as over, so its own read goes next and its final gets its time. One that
  // is never read as over (ESPN stopped serving it) goes after the same time.
  // An empty list means nothing is on.
  void add_left(uint32_t now) {
    const size_t listed = this->cands;
    for (GamesRead &r : this->pool) {
      bool gone = listed != 0 && this->shown(r.c.t.event);
      for (size_t i = 0; i < listed && gone; i++)
        gone = this->cand[i].t.event != r.c.t.event;
      if (!gone) {
        r.left_ms = 0;
        continue;
      }
      if (r.left_ms == 0)
        r.left_ms = now == 0 ? 1 : now;
      if (now - (r.final_ms != 0 ? r.final_ms : r.left_ms) >= kTileFinalHoldS * 1000)
        continue;
      GamesCand c = r.c;
      c.t.state = TileState::FINAL;
      this->add(c);
    }
  }

  // What the board draws: spot i is the game at place i.
  GamesIn board(std::array<Spot, kTilesMax> &spots, uint32_t now) const {
    GamesIn in;
    in.n = this->n;
    in.t = now;
    in.spot = spots.data();
    for (size_t p = 0; p < this->n; p++) {
      const GamesRead *r = this->find(this->place[p]);
      spots[p] = r != nullptr ? r->spot : Spot{};
      if (r != nullptr && r->scored_ms != 0)
        spots[p].hit_ms = now - r->scored_ms;
    }
    if (this->traded && now - this->traded_ms < kGamesSweepMs) {
      in.traded_ms = now - this->traded_ms;
      for (size_t p = 0; p < this->n; p++)
        for (size_t q = 0; q < this->n; q++)
          if (this->was[p] == this->place[q])
            in.was[p] = (uint8_t) q;
    }
    return in;
  }

  // A score's show or a trade is on: it moves, so it is drawn more often.
  bool moving(uint32_t now) const {
    if (this->traded && now - this->traded_ms < kGamesSweepMs + 100)
      return true;
    for (size_t p = 0; p < this->n; p++) {
      const GamesRead *r = this->find(this->place[p]);
      if (r != nullptr && r->scored_ms != 0 && r->spot.word[0] != '\0' && now - r->scored_ms < kGamesShowMs + 100)
        return true;
    }
    return false;
  }

 protected:
  std::array<TileGame, kGamesCandMax> tiles_;  // step's own, here so it isn't on the stack

  static bool in_(const std::array<uint32_t, kTilesMax> &a, uint32_t event) {
    for (uint32_t e : a)
      if (event != 0 && e == event)
        return true;
    return false;
  }
  bool ahead_(const TileGame &a, const TileGame &b) const {
    const bool wa = this->wanted(a.event) || in_(this->spare, a.event);
    const bool wb = this->wanted(b.event) || in_(this->spare, b.event);
    return wa != wb ? wa : detail::tile_before(a, b);
  }
  static int along_(TileState s) { return s == TileState::PRE ? 0 : s == TileState::LIVE ? 1 : 2; }

  // A listed game as its own last read has it, when that is further along.
  TileGame fresh_(TileGame t, uint32_t now) const {
    t.ended_s = UINT32_MAX;
    const GamesRead *r = this->find(t.event);
    if (r == nullptr || !r->ok)
      return t;
    if (along_(r->spot.state) > along_(t.state))
      t.state = r->spot.state;
    if (r->final_ms != 0)
      t.ended_s = (now - r->final_ms) / 1000;
    else if (t.state == TileState::FINAL && r->spot.state != TileState::FINAL && r->fails < 4)
      t.ended_s = 0;  // the list has the end first: its own read is next
    t.threat = r->spot.threat;
    t.scored_ms = r->scored_ms != 0 && r->spot.word[0] != '\0' ? now - r->scored_ms : UINT32_MAX;
    return t;
  }

  void keep_(const GamesCand &c) {
    GamesRead *r = this->find(c.t.event);
    if (r == nullptr) {
      for (GamesRead &e : this->pool) {
        if (this->wanted(e.c.t.event) || this->shown(e.c.t.event) || in_(this->spare, e.c.t.event))
          continue;
        if (r == nullptr || e.c.t.event == 0 || (r->c.t.event != 0 && e.read_ms < r->read_ms))
          r = &e;
      }
      if (r == nullptr)
        return;  // four wanted and four on the screen: next step
      *r = GamesRead{};
    }
    r->c = c;
  }

  uint32_t every_(const GamesRead &r, int64_t tnow) const {
    if (r.fails > 0)
      return kGamesFailMs << (r.fails > 4 ? 3 : r.fails - 1);
    if (!r.ok)
      return 1;
    if (along_(r.c.t.state) > along_(r.spot.state))
      return kGamesHotMs;  // the list saw it start, or end
    if (r.spot.state == TileState::FINAL)
      return 0;
    if (r.spot.state == TileState::LIVE)
      return r.c.t.event == this->place[0] ? kGamesHotMs : kGamesLiveMs;
    return r.c.t.start - tnow < 600 ? kGamesSoonMs : kGamesLaterMs;
  }

  // A spare's read can go on the screen: one of the game under way or just
  // over. A read from before it started, kept from when it was a picked game,
  // would put a game up that the next reads may never get.
  static bool stands_(const GamesRead *r) { return r != nullptr && r->ok && r->spot.state != TileState::PRE; }

  // The live games next in line after the ones picked, `count` of them, from
  // step's list. One stays the spare while it is live, so the game standing in
  // doesn't change with the others' scores, unless it can't be read either:
  // then the next one is tried. One on the screen that ends stays beside them
  // for its final, as a picked game does: two minutes, or half a minute when
  // a live one is read and waiting.
  void spares_(size_t count, uint32_t now) {
    const std::array<uint32_t, kTilesMax> before = this->spare;
    // The order they are taken in. 0: the spares there are, the ones on the
    // screen first and each where it was, so two games that can't be read
    // don't change which game stands in. 1: a game not tried yet, the best one
    // to watch first. 2: one whose reads failed, the one tried longest ago
    // first, so two that can't be read don't keep a third from its turn.
    struct Turn {
      int rank;
      uint32_t order;
    };
    auto turn = [&](const TileGame &t) -> Turn {
      const GamesRead *r = this->find(t.event);
      const bool failed = r != nullptr && !stands_(r) && r->fails >= 4;
      int was = -1;
      for (size_t k = 0; k < kTilesMax; k++)
        was = before[k] == t.event ? (int) k : was;
      if (failed || (was >= 0 && r != nullptr && !r->ok && r->good_ms != 0))
        return {2, UINT32_MAX - (now - r->read_ms)};
      if (was < 0)
        return {1, 0};
      return {0, (this->shown(t.event) ? 0u : (uint32_t) kTilesMax) + (uint32_t) was};
    };
    std::array<int8_t, kTilesMax> at{-1, -1, -1, -1};
    this->spare = {};
    size_t k = 0;
    // The ones on the screen that ended from..to seconds ago. seat_ takes the
    // spares in this order, so a final past its first half minute is behind
    // the live ones.
    auto finals = [&](uint32_t from, uint32_t to) {
      for (uint32_t e : before) {
        for (size_t i = 0; i < this->cands && e != 0 && k < kTilesMax; i++) {
          const TileGame &t = this->tiles_[i];
          if (t.event != e || t.state != TileState::FINAL || t.ended_s < from || t.ended_s >= to ||
              !this->shown(e) || this->wanted(e))
            continue;
          this->spare[k] = e;
          at[k++] = (int8_t) i;
        }
      }
    };
    finals(0, kTileFinalSeenS);
    for (const size_t end = k + count; k < end && k < kTilesMax; k++) {
      int best = -1;
      Turn best_turn{0, 0};
      for (size_t i = 0; i < this->cands; i++) {
        const TileGame &t = this->tiles_[i];
        if (t.state != TileState::LIVE || this->wanted(t.event) || in_(this->spare, t.event))
          continue;
        const Turn r = turn(t);
        if (best < 0 || r.rank < best_turn.rank ||
            (r.rank == best_turn.rank &&
             (r.order < best_turn.order ||
              (r.order == best_turn.order && detail::tile_before(t, this->tiles_[best]))))) {
          best = (int) i;
          best_turn = r;
        }
      }
      if (best < 0)
        break;
      this->spare[k] = this->tiles_[best].event;
      at[k] = (int8_t) best;
    }
    finals(kTileFinalSeenS, kTileFinalHoldS);
    for (k = 0; k < kTilesMax; k++) {
      if (at[k] < 0)
        continue;
      // What is left of an earlier turn that ended with failed reads is no
      // start: it is read as a new game
      GamesRead *r = this->find(this->spare[k]);
      if (r != nullptr && !in_(before, this->spare[k]) && (!r->ok || (r->fails >= 4 && !stands_(r))))
        *r = GamesRead{};
      this->keep_(this->cand[at[k]]);
    }
  }

  // Puts the wanted games that have been read on the screen, and a spare for
  // each of the `off` that can't be. Each keeps its place, and a new one takes
  // the place of one that left.
  void seat_(size_t most, size_t off, uint32_t now) {
    std::array<uint32_t, kTilesMax> on{};
    size_t c = 0;
    for (uint32_t e : this->want) {
      const GamesRead *r = this->find(e);
      if (r != nullptr && r->ok)
        on[c++] = e;
    }
    size_t stood = 0;
    for (uint32_t e : this->spare) {
      const GamesRead *r = this->find(e);
      if (stood < off && c < most && stands_(r)) {
        on[c++] = e;
        stood++;
      }
    }
    size_t coming = 0;  // picked games with no read yet
    for (uint32_t e : this->want) {
      const GamesRead *r = this->find(e);
      coming += e != 0 && (r == nullptr || (!r->ok && r->good_ms == 0)) ? 1 : 0;
    }
    for (size_t p = 0; p < this->n && c < most; p++) {  // still up until the new one is read
      const GamesRead *r = this->find(this->place[p]);
      if (in_(on, this->place[p]) || r == nullptr || !r->ok)
        continue;
      // A final that had its time and isn't picked waits for no read when
      // the only places open are those of games that can't be read: it goes
      if (r->spot.state == TileState::FINAL && coming == 0 && !this->wanted(this->place[p]))
        continue;
      on[c++] = this->place[p];
    }
    std::array<uint32_t, kTilesMax> next{};
    for (size_t p = 0; p < this->n; p++)
      next[p] = in_(on, this->place[p]) ? this->place[p] : 0;
    for (size_t k = 0; k < c; k++) {
      if (in_(next, on[k]))
        continue;
      for (uint32_t &e : next)
        if (e == 0) {
          e = on[k];
          break;
        }
    }
    size_t w = 0;  // close up what is left empty
    for (size_t p = 0; p < kTilesMax; p++)
      if (next[p] != 0)
        next[w++] = next[p];
    for (size_t p = w; p < kTilesMax; p++)
      next[p] = 0;
    if (next == this->place)
      return;
    if (next[0] != this->place[0])
      this->big_ms = now;
    this->place = next;
    this->n = (uint8_t) w;
    this->traded = false;
  }

  void trade_(bool equal, uint32_t now) {
    if (equal)
      return;
    std::array<TileGame, kTilesMax> on;
    TilePick at;
    at.n = this->n;
    for (size_t p = 0; p < this->n; p++) {
      const GamesRead *r = this->find(this->place[p]);
      on[p] = r != nullptr ? this->fresh_(r->c.t, now) : TileGame{};
      at.at[p] = (int8_t) p;
    }
    const int big = pick_hot(on.data(), at, 0, now - this->big_ms);
    if (big <= 0 || on[big].scored_ms < kGamesTradeMs)
      return;  // its row's show goes first
    this->was = this->place;
    this->traded = true;
    this->traded_ms = now;
    this->big_ms = now;
    const uint32_t e = this->place[0];
    this->place[0] = this->place[big];
    this->place[big] = e;
  }
};

}  // namespace espn
