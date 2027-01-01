// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// PFL on the UFC page: a second fight card beside the UFC's (ufc.h), and which
// of the two has the page on a night with both. ESPN sends PFL's card in the
// UFC's shape under mma/pfl, with no plays, no judges' cards and often no
// weight class. Empty while the league is off (league_switches.h).
//
// The rule: one bout at a time, and a live fight leaves the page only for a
// live fight with a fighter the owner follows, unless it has one itself. Then
// comes a bout with a fighter they follow, a bout being fought, and the UFC
// before PFL. Between two waits, the one with their fighter's bout.
//
// Pure, with no ESPHome includes, so the host tests compile it.
#pragma once

#include "league_switches.h"

#if LEAGUE_PFL()

#include "sport_turn.h"
#include "ufc_result.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// A bout that just ended keeps the page this long for its result to come in,
// when it hasn't yet
constexpr uint32_t kFightResultMs = 60 * 1000;

// What one card has for the page now
struct FightSide {
  const UfcCard *card{nullptr};
  uint32_t held{0};      // the bout that just ended (ufc_still_held), 0 for none
  bool known{false};     // read, and not out of date (ufc_stale)
  bool settling{false};  // the held bout's result hasn't had its splash yet
  bool raises{true};     // puts the page up on the Scoreboard by itself (fight_card_on), also with its reads failing
  uint32_t held_ms{0};   // when the held bout ended
  bool any{false};       // every bout on it counts (fight_any)
};

// Whether the bout that just ended still has its result to show: its splash is
// waiting or playing, or ESPN hasn't sent the result and there is time left.
// s is the card's own last splash.
inline bool fight_settling(uint32_t held, uint32_t held_ms, const UfcSplash &s, uint32_t now_ms) {
  return held != 0 && (s.bout == held ? ufc_splash_on(s, held, now_ms) : now_ms - held_ms < kFightResultMs);
}

namespace detail {

struct FightBout {
  const UfcBout *b{nullptr};  // the card's bout for the page, null for none
  bool mine{false};           // with a fighter the owner follows
  bool on{false};             // being fought
  bool settling{false};       // over, with its result still to show
};

inline FightBout fight_bout(const FightSide &s, const UfcFollow &f) {
  FightBout out;
  const int i = s.known && s.card != nullptr && s.card->valid ? ufc_pick(*s.card, s.held, f, s.any) : -1;
  if (i < 0)
    return out;
  out.b = &s.card->bout[i];
  out.mine = ufc_mine(*out.b, f);
  out.on = ufc_on(out.b->state);
  out.settling = s.settling && out.b->id == s.held && out.b->state == UfcState::FINAL;
  return out;
}

constexpr int kFightHeld = 2;  // the rank of a bout that ended and has shown its result

// How much a card wants the page when no live fight has it
inline int fight_rank(const FightSide &s, const FightBout &x) {
  if (x.b == nullptr)
    return -1;
  if (x.on)
    return x.mine ? 6 : 4;
  if (x.mine && (x.settling || ufc_walking(x.b->state)))
    return 5;
  if (ufc_walking(x.b->state))
    return 3;
  if (s.held != 0 && x.b->id == s.held)
    return kFightHeld;
  // Its bout is a later one, but the card is under way
  return ufc_any_on(*s.card, s.held) ? 1 : 0;
}

}  // namespace detail

// Whether PFL has the page, rather than the UFC. pfl_up: it has it now.
inline bool fight_pfl_up(bool pfl_up, const FightSide &ufc, const FightSide &pfl, const UfcFollow &f) {
  // The page is up for one of them only: in Favorite teams, the one with the
  // followed fighter, whatever is being fought on the other
  if (pfl.raises != ufc.raises)
    return pfl.raises;
  const detail::FightBout u = detail::fight_bout(ufc, f), p = detail::fight_bout(pfl, f);
  const detail::FightBout &cur = pfl_up ? p : u, &other = pfl_up ? u : p;
  if ((cur.on || cur.settling) && (cur.mine || !other.on || !other.mine))
    return pfl_up;
  const int pr = detail::fight_rank(pfl, p), ur = detail::fight_rank(ufc, u);
  if (pr == detail::kFightHeld && ur == pr)
    return (int32_t) (pfl.held_ms - ufc.held_ms) > 0;  // the newer result
  if (pr == ur && p.mine != u.mine)
    return p.mine;
  return pr > ur;
}

// Whether every bout on a card counts, whoever is in it: by the UFC chip in
// Live games (chip), on a card Fight cards takes in. The UFC's always does
// while PFL is off.
inline bool fight_any(bool pfl, const UfcFollow &f, bool chip) {
  return chip && (pfl ? f.pfl != 0 : f.pfl == 0 || f.cards != (uint8_t) UfcCards::OFF);
}

// Whether a card puts the page up on the Scoreboard. any: fight_any. Else a
// followed fighter's bout does.
inline bool fight_card_on(const UfcCard &c, const UfcFollow &f, uint32_t held, bool any) {
  return any ? ufc_any_on(c, held) : ufc_on_for(c, f, held);
}

// The bout Game-day wake is for, with one due on both cards. The wake takes a
// new id for a new bout, so this gives the one that came due last, and keeps
// it when that one ends before the other: the other is no news.
struct FightDue {
  uint64_t seen[2]{};  // each card's last (ufc_due)
  uint64_t last{0};
  // ufc and pfl: ufc_due of each card, 0 for none
  uint64_t step(uint64_t ufc, uint64_t pfl) {
    const uint64_t id[2] = {ufc, pfl};
    if (ufc == 0 && pfl == 0)
      return 0;
    for (int i = 0; i < 2; i++)
      if (id[i] != 0 && id[i] != this->seen[i])
        this->last = this->seen[i] = id[i];
    return this->last;
  }
};

// What a press on the remote holds off the screen (SportHeld, sport_turn.h):
// the bout or card that has the page, so the other card's comes up as ever
// once it takes the page. ufc and pfl: ufc_held_id of each card, 0 for none.
inline uint64_t fight_held_id(bool pfl_up, uint64_t ufc, uint64_t pfl) {
  pfl = pfl != 0 ? pfl ^ (1ull << 62) : 0;  // the two cards' ids never meet
  const uint64_t up = pfl_up ? pfl : ufc;
  return up != 0 ? up : pfl_up ? ufc : pfl;
}

// Whether a card is read: one with bouts the owner can see. The UFC's always
// is while PFL is off.
inline bool fight_card_read(bool pfl, const UfcFollow &f) {
  if (f.fighter[0].id != 0)
    return true;
  return pfl ? f.pfl != 0 : f.pfl == 0 || f.cards != (uint8_t) UfcCards::OFF;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#endif  // LEAGUE_PFL()
