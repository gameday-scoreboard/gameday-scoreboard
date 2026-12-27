// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Golf moments: which of the golf page's short films a new read of an ESPN
// golf scoreboard calls for, found by comparing it with the read before.
// Header only and pure: no ESPHome, no heap, no clock. Host tested in
// tests/test_golf_moments.cpp.
//
// Every moment comes from data ESPN sent, one read late: a film can show
// the golfer, hole, strokes, totals and places carried here, and must make
// up nothing else (no putt length, no shot). LPGA and DP World send rounds
// without holes, so only the new leader, the cut line and the playoff can
// fire there.
//
// The first read after boot (or after reset_golf_moments) only learns the
// field and fires nothing, so a panel that starts mid-round doesn't replay
// every eagle already on the board.
#pragma once

#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "golf_scores.h"

namespace espn {
namespace golf {

// Golfers one read can carry. A PGA Tour field is at most 156; a read with
// more keeps the first kMaxField (ESPN lists the field by position).
constexpr int kMaxField = 160;
// Golfers a leader, back nine or playoff moment names. A bigger tie at the
// top fires no new-leader moment (the film can't name them all) but still
// fires a playoff.
constexpr int kMaxTop = 4;
// Moments one read can return. Past that the least important are dropped
// (GolfMoments::dropped counts them).
constexpr int kMaxMoments = 12;
constexpr int kCutRows = 5;  // golfers the cut line film shows, three through and two out
constexpr int8_t kNoCut = INT8_MIN;

// A course's par and yards per hole, as ESPN's leaderboard sends them. 0 is
// not sent; with any par missing, no eagle or birdie fires.
struct MomentCourse {
  std::array<uint8_t, kHoles> par{};
  std::array<uint16_t, kHoles> yards{};
};

// One read: the field parsed from the scoreboard, and what its status says.
struct GolfRead {
  const GolfCompetitor *field = nullptr;
  uint16_t count = 0;
  uint8_t round = 0;            // status.period, 1 to 4; 0 when not sent
  bool round_complete = false;  // the status says `round` is over
  bool playoff = false;         // the status says a playoff is on or was played
  int8_t cut = kNoCut;          // the cut score to par, once ESPN sends one
  // One per golfer of `field`, nonzero for a golfer the board has as out of
  // the tournament (missed the cut or withdrew; espn_parse_impl.h gone_).
  // They aren't in the standings. Null when not known.
  const uint8_t *gone = nullptr;
  const char *winner_id = nullptr;  // the winner's athlete id, once ESPN names one
  const MomentCourse *course = nullptr;
  const char *const *followed = nullptr;  // athlete ids the owner follows
  uint8_t followed_count = 0;
};

// In order of importance: when a read has more than kMaxMoments, the last
// kinds are dropped first.
enum class GolfMomentKind : uint8_t {
  kPlayoffWinner,
  kPlayoff,
  kHoleInOne,
  kNewLeader,
  kEagle,  // eagle or better (an albatross too)
  kCutLine,
  kBackNine,  // Sunday back nine
  kBirdiePutt,  // a followed golfer's birdie; ESPN doesn't say how it went in
};

// What one film needs. Golfer numbers are indexes into GolfRead::field of
// the read that fired it; -1 is none.
struct GolfMoment {
  GolfMomentKind kind = GolfMomentKind::kBirdiePutt;
  // Hole moments (hole in one, eagle, birdie): one golfer on one hole.
  int16_t golfer = -1;
  uint8_t round = 0;    // 1 to 4
  uint8_t hole = 0;     // 1 to 18
  uint8_t strokes = 0;  // on that hole
  uint8_t par = 0;      // 0 when not known
  uint16_t yards = 0;   // 0 when not known
  // Totals to par and places from the read before and this one. A golfer
  // not in the standings has kNoTotal and place 0.
  int16_t total_before = kNoTotal;
  int16_t total_after = kNoTotal;
  uint8_t place_before = 0;
  uint8_t place_after = 0;
  bool tied_before = false;
  bool tied_after = false;
  // New leader, back nine, playoff, playoff winner: who is on top.
  std::array<int16_t, kMaxTop> top{-1, -1, -1, -1};
  uint8_t top_count = 0;     // how many share the top; past kMaxTop only the first are in `top`
  int16_t total = kNoTotal;  // the top's total to par
  int8_t margin = -1;        // strokes clear of the next golfer; 0 when tied, -1 when nobody else
  uint8_t thru = 0;          // holes `top[0]` has played in the current round, 0 when not known
  // Cut line.
  int8_t cut = kNoCut;
  uint8_t made = 0;          // golfers through
  int16_t inside = -1;       // a golfer on the worst score that made it
  int16_t inside_total = kNoTotal;
  uint8_t at_inside = 0;     // golfers on that score
  int16_t outside = -1;      // a golfer on the best score that missed
  int16_t outside_total = kNoTotal;
  uint8_t at_outside = 0;
  // The five rows the film shows: the last three through, the one on the
  // number third, then the best two that missed. Field indices, -1 for none.
  std::array<int16_t, kCutRows> rows{-1, -1, -1, -1, -1};
  std::array<int16_t, kCutRows> row_total{kNoTotal, kNoTotal, kNoTotal, kNoTotal, kNoTotal};
};

struct GolfMoments {
  std::array<GolfMoment, kMaxMoments> list{};
  uint8_t count = 0;
  uint8_t dropped = 0;
};

// What one golfer looked like in the read before. 20 bytes.
struct GolferMemo {
  uint32_t id = 0;  // ESPN athlete id; 0 is a free slot
  // Bit r * 18 + h: round r + 1, hole h + 1 had a score in an earlier read.
  std::array<uint8_t, (kRounds * kHoles + 7) / 8> seen{};
  int16_t total = kNoTotal;
  uint8_t place = 0;
  uint8_t flags = 0;
};

// Kept between reads: 3232 bytes on the host, so a panel keeps it in PSRAM.
// Only the main loop reads and writes it, as each golf read is applied.
struct GolfMomentState {
  std::array<GolferMemo, kMaxField> golfers{};
  std::array<uint32_t, kMaxTop> top{};  // the top in the read before, the first kMaxTop of a bigger tie
  uint8_t top_count = 0;
  uint32_t last_sole_leader = 0;
  bool primed = false;
  bool cut_done = false;
  bool back_nine_done = false;
  bool playoff_done = false;
  bool winner_done = false;
};

// Field by field, so no 3 KB temporary lands on the caller's stack.
inline void reset_golf_moments(GolfMomentState &s) {
  s.golfers.fill(GolferMemo{});
  s.top.fill(0);
  s.top_count = 0;
  s.last_sole_leader = 0;
  s.primed = false;
  s.cut_done = false;
  s.back_nine_done = false;
  s.playoff_done = false;
  s.winner_done = false;
}

namespace detail {

constexpr uint8_t kMemoTied = 1;
constexpr uint8_t kMemoVisited = 2;
constexpr uint8_t kMemoLed = 4;  // first, alone or tied, in the read before

// "4585549" to 4585549; 0 for anything else.
inline uint32_t athlete_number(const char *id) {
  if (id == nullptr || id[0] < '0' || id[0] > '9') return 0;
  char *end = nullptr;
  unsigned long v = strtoul(id, &end, 10);
  if (*end != '\0' || v > 0xFFFFFFFFul) return 0;
  return static_cast<uint32_t>(v);
}

inline bool round_played(const GolfCompetitor &g, int r) { return g.round_to_par[r] != kNotPlayed; }

inline int holes_in(const GolfCompetitor &g, int r) {
  int n = 0;
  for (int h = 0; h < kHoles; h++) n += g.strokes[r][h] != 0;
  return n;
}

// A round ESPN has a score for and, when it sends holes, all 18 of them.
inline bool round_finished(const GolfCompetitor &g, int r) {
  if (!round_played(g, r)) return false;
  int n = holes_in(g, r);
  return n == 0 || n == kHoles;
}

// The golfer's total to par, or kNoTotal when they aren't in the standings:
// no round yet, a round before the current one not finished (withdrawn), or
// past the cut over it. A golfer GolfRead::gone marks is left out before
// this; it's what tells a missed cut in round 3 from a golfer yet to tee off.
inline int16_t standing_total(const GolfRead &read, const GolfCompetitor &g) {
  int total = 0;
  bool any = false;
  for (int r = 0; r < kRounds; r++) {
    if (!round_played(g, r)) continue;
    total += g.round_to_par[r];
    any = true;
  }
  if (!any) return kNoTotal;
  for (int r = 1; r < read.round && r <= kRounds; r++) {
    if (!round_finished(g, r - 1)) return kNoTotal;
  }
  if (read.cut != kNoCut && read.round >= 3) {
    if (!round_played(g, 0) || !round_played(g, 1)) return kNoTotal;
    if (g.round_to_par[0] + g.round_to_par[1] > read.cut) return kNoTotal;
  }
  return static_cast<int16_t>(total);
}

// The course's pars fit this golfer's round: ESPN's to-par for it equals
// the strokes over par on the holes played. Fails on a round played on
// another course (the RSM plays two in rounds 1 and 2), and when ESPN
// sends no to-par for the round. Eagles and birdies take the par ESPN sent
// for the hole when there is one and need this only without it; the yards
// always come from the course, so they need it.
inline bool course_fits(const GolfRead &read, const GolfCompetitor &g, int r) {
  if (read.course == nullptr || !round_played(g, r)) return false;
  int over = 0;
  for (int h = 0; h < kHoles; h++) {
    if (g.strokes[r][h] == 0) continue;
    if (read.course->par[h] == 0) return false;
    over += g.strokes[r][h] - read.course->par[h];
  }
  return over == g.round_to_par[r];
}

inline bool is_followed(const GolfRead &read, const GolfCompetitor &g) {
  if (read.followed == nullptr) return false;
  for (int i = 0; i < read.followed_count; i++) {
    if (read.followed[i] != nullptr && strcmp(read.followed[i], g.id.data()) == 0) return true;
  }
  return false;
}

inline void add(GolfMoments &out, const GolfMoment &m) {
  if (out.count < kMaxMoments) {
    out.list[out.count++] = m;
    return;
  }
  out.dropped++;
  int worst = 0;
  for (int i = 1; i < kMaxMoments; i++) {
    if (out.list[i].kind > out.list[worst].kind) worst = i;
  }
  if (m.kind < out.list[worst].kind) out.list[worst] = m;
}

inline int find_slot(GolfMomentState &s, int hint, uint32_t id) {
  if (hint < kMaxField && s.golfers[hint].id == id) return hint;
  for (int i = 0; i < kMaxField; i++) {
    if (s.golfers[i].id == id) return i;
  }
  return -1;
}

inline int free_slot(GolfMomentState &s, int hint) {
  if (hint < kMaxField && s.golfers[hint].id == 0) return hint;
  for (int i = 0; i < kMaxField; i++) {
    if (s.golfers[i].id == 0) return i;
  }
  return -1;
}

inline void fill_top(const GolfRead &read, const int16_t *totals, int n, int16_t best, GolfMoment &m) {
  m.total = best;
  m.top_count = 0;
  int16_t second = kNoTotal;
  for (int i = 0; i < n; i++) {
    if (totals[i] == kNoTotal) continue;
    if (totals[i] == best) {
      if (m.top_count < kMaxTop) m.top[m.top_count] = static_cast<int16_t>(i);
      if (m.top_count < 255) m.top_count++;
    } else if (second == kNoTotal || totals[i] < second) {
      second = totals[i];
    }
  }
  if (m.top_count > 1) {
    m.margin = 0;
  } else if (second != kNoTotal) {
    int gap = second - best;
    m.margin = static_cast<int8_t>(gap > 127 ? 127 : gap);
  }
  const GolfCompetitor &lead = read.field[m.top[0]];
  m.thru = (read.round != 0 && lead.current_round == read.round) ? lead.thru : 0;
}

// Picks the cut film's rows: inside, the three through with the worst 36
// hole totals, the later in ESPN's order first on a tie, so the third row is
// the last golfer on the number; outside, the two that missed with the best
// totals, the earlier first. Three passes over the field each side, no list.
inline void cut_rows(const GolfRead &read, GolfMoment &m) {
  constexpr int kIn = 3;
  int16_t in[kIn]{-1, -1, -1};
  int16_t out[kCutRows - kIn]{-1, -1};
  int16_t in_t[kIn]{}, out_t[kCutRows - kIn]{};
  const int n = read.count;
  auto t36 = [&](int i) { return static_cast<int16_t>(read.field[i].round_to_par[0] + read.field[i].round_to_par[1]); };
  auto taken = [](const int16_t *list, int k, int i) {
    for (int j = 0; j < k; j++)
      if (list[j] == i) return true;
    return false;
  };
  for (int k = 0; k < kIn; k++) {
    for (int i = 0; i < n; i++) {
      if (!round_finished(read.field[i], 0) || !round_finished(read.field[i], 1)) continue;
      const int16_t t = t36(i);
      if (t > read.cut || taken(in, k, i)) continue;
      if (in[k] < 0 || t >= in_t[k]) {  // >=: the later of a tie
        in[k] = static_cast<int16_t>(i);
        in_t[k] = t;
      }
    }
  }
  for (int k = 0; k < kCutRows - kIn; k++) {
    for (int i = 0; i < n; i++) {
      if (!round_finished(read.field[i], 0) || !round_finished(read.field[i], 1)) continue;
      const int16_t t = t36(i);
      if (t <= read.cut || taken(out, k, i)) continue;
      if (out[k] < 0 || t < out_t[k]) {  // <: the earlier of a tie
        out[k] = static_cast<int16_t>(i);
        out_t[k] = t;
      }
    }
  }
  // in[0] is the one on the number: it goes third, the others above it in
  // ESPN's order. With fewer than three through, the top rows stay empty.
  for (int k = 0; k < kIn; k++) {
    const int row = kIn - 1 - k;
    m.rows[row] = in[k];
    m.row_total[row] = in[k] >= 0 ? in_t[k] : kNoTotal;
  }
  for (int k = 0; k < kCutRows - kIn; k++) {
    m.rows[kIn + k] = out[k];
    m.row_total[kIn + k] = out[k] >= 0 ? out_t[k] : kNoTotal;
  }
}

}  // namespace detail

// Compares `read` with the read before (kept in `state`), fills `out` with
// the moments that fire and updates `state`. An empty read changes nothing.
inline void detect_golf_moments(const GolfRead &read, GolfMomentState &state, GolfMoments &out) {
  out = GolfMoments{};
  if (read.field == nullptr || read.count == 0) return;
  const int n = read.count < kMaxField ? read.count : kMaxField;
  const bool fire = state.primed;

  // This read's standings (320 bytes of the caller's stack).
  int16_t totals[kMaxField];
  int16_t best = kNoTotal;
  for (int i = 0; i < n; i++) {
    const bool out_of_it = read.gone != nullptr && read.gone[i] != 0;
    totals[i] = out_of_it ? kNoTotal : detail::standing_total(read, read.field[i]);
    if (totals[i] != kNoTotal && (best == kNoTotal || totals[i] < best)) best = totals[i];
  }

  for (auto &memo : state.golfers) memo.flags &= static_cast<uint8_t>(~detail::kMemoVisited);

  // Hole moments, golfer by golfer.
  for (int i = 0; i < n; i++) {
    const GolfCompetitor &g = read.field[i];
    uint8_t place = 0;
    bool tied = false;
    if (totals[i] != kNoTotal) {
      int ahead = 0, same = 0;
      for (int j = 0; j < n; j++) {
        if (totals[j] == kNoTotal) continue;
        if (totals[j] < totals[i]) ahead++;
        if (totals[j] == totals[i]) same++;
      }
      place = static_cast<uint8_t>(ahead + 1 > 255 ? 255 : ahead + 1);
      tied = same > 1;
    }
    const uint32_t id = detail::athlete_number(g.id.data());
    if (id == 0) continue;
    int slot = detail::find_slot(state, i, id);
    const bool known = slot >= 0;
    if (!known) {
      slot = detail::free_slot(state, i);
      if (slot < 0) continue;
      state.golfers[slot] = GolferMemo{};
      state.golfers[slot].id = id;
    }
    GolferMemo &memo = state.golfers[slot];
    const bool followed = detail::is_followed(read, g);
    for (int r = 0; r < kRounds; r++) {
      bool fits = false, fits_checked = false;
      for (int h = 0; h < kHoles; h++) {
        const uint8_t strokes = g.strokes[r][h];
        if (strokes == 0) continue;
        const int bit = r * kHoles + h;
        const uint8_t mask = static_cast<uint8_t>(1u << (bit & 7));
        if (memo.seen[bit >> 3] & mask) continue;
        memo.seen[bit >> 3] |= mask;
        if (!fire || !known) continue;
        if (!fits_checked) {
          fits = detail::course_fits(read, g, r);
          fits_checked = true;
        }
        // The hole's par as ESPN scored it, on whichever course the round
        // was played; else the course's, when its pars fit this round.
        uint8_t par = hole_par(g, r, h);
        if (par == 0 && fits) par = read.course->par[h];
        GolfMoment m;
        if (strokes == 1) {
          m.kind = GolfMomentKind::kHoleInOne;
        } else if (par != 0 && strokes + 2 <= par) {
          m.kind = GolfMomentKind::kEagle;
        } else if (par != 0 && followed && strokes + 1 == par) {
          m.kind = GolfMomentKind::kBirdiePutt;
        } else {
          continue;
        }
        m.golfer = static_cast<int16_t>(i);
        m.round = static_cast<uint8_t>(r + 1);
        m.hole = static_cast<uint8_t>(h + 1);
        m.strokes = strokes;
        m.par = par;
        if (fits) m.yards = read.course->yards[h];
        m.total_before = memo.total;
        m.total_after = totals[i];
        m.place_before = memo.place;
        m.place_after = place;
        m.tied_before = (memo.flags & detail::kMemoTied) != 0;
        m.tied_after = tied;
        detail::add(out, m);
      }
    }
    const bool led = memo.place == 1;
    memo.total = totals[i];
    memo.place = place;
    memo.flags = static_cast<uint8_t>(detail::kMemoVisited | (tied ? detail::kMemoTied : 0) |
                                      (led ? detail::kMemoLed : 0));
  }
  // Golfers no longer in the read give up their slot.
  for (auto &memo : state.golfers) {
    if (!(memo.flags & detail::kMemoVisited)) memo = GolferMemo{};
  }

  // The top of the standings, and whether it changed.
  GolfMoment top;
  std::array<uint32_t, kMaxTop> top_ids{};
  if (best != kNoTotal) {
    detail::fill_top(read, totals, n, best, top);
    for (int k = 0; k < top.top_count && k < kMaxTop; k++) {
      top_ids[k] = detail::athlete_number(read.field[top.top[k]].id.data());
    }
  }
  bool top_changed = top.top_count != state.top_count;
  for (int k = 0; !top_changed && k < top.top_count && k < kMaxTop; k++) {
    bool was = false;
    for (int j = 0; j < state.top_count && j < kMaxTop; j++) was |= state.top[j] == top_ids[k];
    top_changed = !was;
  }
  // The lead changes about 20 times in rounds 1 and 2 (the RSM: 19 and 10),
  // too often for a film each, so only rounds 3 and 4 fire, unless a
  // followed golfer is in the new top.
  bool followed_on_top = false;
  for (int k = 0; k < top.top_count && k < kMaxTop; k++) {
    followed_on_top |= detail::is_followed(read, read.field[top.top[k]]);
  }
  const bool leader_film = fire && (read.round >= 3 || followed_on_top);
  if (top_changed && top.top_count == 1 && top_ids[0] != state.last_sole_leader) {
    GolfMoment m = top;
    m.kind = GolfMomentKind::kNewLeader;
    if (leader_film) detail::add(out, m);
  } else if (top_changed && top.top_count >= 2 && top.top_count <= kMaxTop) {
    // A tie: the film crowns top[0], so that is a golfer who wasn't on top
    // in the read before, the first ESPN lists. A tie that only lost a
    // golfer has none and is no new leader. Their own memo says who was on
    // top: state.top has only the first kMaxTop of a bigger tie.
    int k = 0;
    for (; k < top.top_count; k++) {
      const int slot = detail::find_slot(state, top.top[k], top_ids[k]);
      if (slot < 0 || !(state.golfers[slot].flags & detail::kMemoLed)) break;
    }
    if (k < top.top_count) {
      GolfMoment m = top;
      m.kind = GolfMomentKind::kNewLeader;
      std::swap(m.top[0], m.top[k]);
      const GolfCompetitor &lead = read.field[m.top[0]];
      m.thru = (read.round != 0 && lead.current_round == read.round) ? lead.thru : 0;
      if (leader_film) detail::add(out, m);
    }
  }
  if (top.top_count == 1) state.last_sole_leader = top_ids[0];
  state.top = top_ids;
  state.top_count = top.top_count;

  // The cut: once, when round 2 is over and ESPN has sent the cut score.
  const bool round2_over = read.round > 2 || (read.round == 2 && read.round_complete);
  if (!state.cut_done && round2_over && read.cut != kNoCut) {
    state.cut_done = true;
    GolfMoment m;
    m.kind = GolfMomentKind::kCutLine;
    m.cut = read.cut;
    int made = 0;
    for (int i = 0; i < n; i++) {
      const GolfCompetitor &g = read.field[i];
      if (!detail::round_finished(g, 0) || !detail::round_finished(g, 1)) continue;
      const int16_t t36 = static_cast<int16_t>(g.round_to_par[0] + g.round_to_par[1]);
      if (t36 <= read.cut) {
        made++;
        if (m.inside_total == kNoTotal || t36 > m.inside_total) {
          m.inside_total = t36;
          m.inside = static_cast<int16_t>(i);
          m.at_inside = 0;
        }
        if (t36 == m.inside_total && m.at_inside < 255) m.at_inside++;
      } else {
        if (m.outside_total == kNoTotal || t36 < m.outside_total) {
          m.outside_total = t36;
          m.outside = static_cast<int16_t>(i);
          m.at_outside = 0;
        }
        if (t36 == m.outside_total && m.at_outside < 255) m.at_outside++;
      }
    }
    m.made = static_cast<uint8_t>(made > 255 ? 255 : made);
    detail::cut_rows(read, m);
    if (fire) detail::add(out, m);
  }

  // Sunday back nine: once in round 4, when a leader has played the front
  // nine and is still out on the course.
  if (!state.back_nine_done && read.round == 4 && best != kNoTotal) {
    for (int k = 0; k < top.top_count && k < kMaxTop; k++) {
      const GolfCompetitor &g = read.field[top.top[k]];
      bool front = true;
      for (int h = 0; h < 9; h++) front &= g.strokes[3][h] != 0;
      if (!front || detail::holes_in(g, 3) >= kHoles) continue;
      state.back_nine_done = true;
      GolfMoment m = top;
      m.kind = GolfMomentKind::kBackNine;
      if (k != 0) std::swap(m.top[0], m.top[k]);
      m.thru = static_cast<uint8_t>(detail::holes_in(g, 3));
      if (fire) detail::add(out, m);
      break;
    }
  }

  // Playoff, then its winner.
  if (!state.playoff_done && read.playoff) {
    state.playoff_done = true;
    GolfMoment m = top;
    m.kind = GolfMomentKind::kPlayoff;
    m.thru = 0;
    if (fire) detail::add(out, m);
  }
  if (!state.winner_done && state.playoff_done && read.winner_id != nullptr && read.winner_id[0] != '\0') {
    for (int i = 0; i < n; i++) {
      if (strcmp(read.field[i].id.data(), read.winner_id) != 0) continue;
      state.winner_done = true;
      GolfMoment m;
      m.kind = GolfMomentKind::kPlayoffWinner;
      m.golfer = static_cast<int16_t>(i);
      m.top[0] = static_cast<int16_t>(i);
      m.top_count = 1;
      m.total = totals[i];
      m.total_after = totals[i];
      if (fire) detail::add(out, m);
      break;
    }
  }

  state.primed = true;
}

}  // namespace golf
}  // namespace espn
