// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The finals rotation: what a live mode shows on a panel with no team picked
// when nothing is live. The games later today under a "Later today" header
// (and a "Tomorrow" one where ESPN's day runs past the panel's midnight),
// then a header per game day and league ("Yesterday's NHL scores") and that
// day's finals, and a "Next: BOS at NYR Thu 6:00 PM" card when nothing is
// left today, round and round. Pure, with no ESPHome includes, so the host
// tests compile it directly.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "espn_parse.h"
#include "league_mask.h"
#include "psram.h"

namespace espn {

// The rotation's finals and games to come live in PSRAM on the panel. A
// panel with no team keeps every league's, up to kRecapCap a day each, about
// 200 bytes a game with its short strings stored inline: more than internal
// RAM can spare.
template<class T> using RecapList = PsVector<T>;

// Stable insertion sort, in place. Must stay in place of std::stable_sort,
// which takes a heap buffer in internal RAM on every call. Its merge sort
// also failed the firmware link in gameday.cpp ("l32r: literal target out of
// range"). The lists are a day's finals at most, so n squared is cheap here.
template<class It, class Less> void recap_stable_sort(It first, It last, Less less) {
  if (first == last)
    return;
  for (It i = std::next(first); i != last; ++i) {
    auto v = std::move(*i);
    It j = i;
    for (; j != first && less(v, *std::prev(j)); --j)
      *j = std::move(*std::prev(j));
    *j = std::move(v);
  }
}

// A day the way ESPN's scoreboard `dates=` parameter counts it for a league:
// US Eastern, shifted like scan_url() (to 4 AM Eastern), so a West Coast
// game that ends at 1 AM Eastern lands on the day it started.
inline int32_t espn_day(int64_t epoch, uint8_t league) {
  int64_t s = epoch - scan_day_shift((League) league);
  return (int32_t) (s >= 0 ? s / 86400 : (s - 86399) / 86400);
}

// Back to an epoch inside that day (noon Eastern), for scan_url().
inline int64_t espn_day_epoch(int32_t day) { return (int64_t) day * 86400 + 17 * 3600; }

// One game day of one league, newest day first in a list: its finals, and
// for today the games not started yet.
struct RecapDay {
  uint8_t league{0};
  int32_t day{0};
  RecapList<Final> finals;
  RecapList<Pending> later;  // today only, best first (pending_before)
};

// Every league's days, newest first. In PSRAM like the lists inside: a scan
// and a walk read rebuild it, all day on a panel with no team.
using RecapDays = PsVector<RecapDay>;

// Walking back for older finals stops once a league has this many.
static const size_t kRecapMinFinals = 4;
// How far back the walk, and the forward search for the next kickoff, look.
static const int kRecapMaxDays = 7;

// One league's walk through ESPN days for the finals rotation, one day read
// per step. Back: from yesterday until the league has kRecapMinFinals finals
// or the walk has read the days the rotation keeps (recap_trim drops a day
// kRecapMaxDays back, so the walk stops a day short of it). Forward, when no game is left
// today: from tomorrow until a day has a kickoff. A walk that ends is tried
// again on a later day, never on every scan.
struct RecapWalk {
  static constexpr uint8_t kDone = kRecapMaxDays + 1;
  uint8_t step{0};  // the next day back (or ahead) to read, 1 to kRecapMaxDays; 0 not started; kDone ended
  int32_t day{0};   // the league's ESPN day the walk ended on, or back, the one it is under way for
  int32_t known{INT32_MIN};  // back: the days before this one were read after they were over

  void finish(int32_t today) {
    this->step = kDone;
    this->day = today;
  }

  // Back: the day to read now, into read_day, or false when there is none.
  // have: the league's finals already held; have_today: today's of them. A
  // new day starts the walk again: what is held for the day it last ended on
  // came from scans while games were still being played, or from none at all
  // with the panel dark, and the days since have not been read. It goes no
  // further back than that day, unless nothing is held.
  bool back_due(int32_t today, size_t have, size_t have_today, int32_t &read_day) {
    if (this->day != today) {
      if (have == 0)
        this->known = INT32_MIN;
      else if (this->step == kDone)
        this->known = this->day;
      this->step = 0;
      this->day = today;
    }
    if (this->step == 0) {
      if (have_today >= kRecapMinFinals) {
        this->finish(today);  // today's scan already had enough
        return false;
      }
      this->step = 1;
    }
    if (this->step >= kRecapMaxDays)
      return false;
    if (today - this->step < this->known) {
      this->finish(today);
      return false;
    }
    read_day = today - this->step;
    return true;
  }
  // Back: a day was read and the league now holds `have` finals from that
  // day on (recap_count's since). It ends on the day back_due was asked for,
  // not on a new one that began while the read ran.
  void back_read(size_t have) {
    if (have >= kRecapMinFinals || ++this->step >= kRecapMaxDays)
      this->finish(this->day);
  }

  // Forward: the day to read now, or false. next: the kickoff the walk found
  // last (0 for none). It starts again once that kickoff has passed, or, when
  // it found none, on a new day.
  bool fwd_due(int32_t today, int64_t next, int64_t now, int32_t &read_day) {
    if (this->step == kDone && next <= now && (next != 0 || this->day != today))
      this->step = 0;
    if (this->step == 0)
      this->step = 1;
    if (this->step > kRecapMaxDays)
      return false;
    read_day = today + this->step;
    return true;
  }
  // Forward: a day was read. found: it has a kickoff still ahead. False when
  // the walk gave up, a week out with no kickoff.
  bool fwd_read(int32_t today, bool found) {
    if (found || ++this->step > kRecapMaxDays) {
      this->finish(today);
      return found;
    }
    return true;
  }
};

// Live games with the finals rotation up: what to read next. The rescan for
// a live game goes first once it is due (its wait is over, Refresh Now, or a
// favorite's kickoff), then a day the rotation still needs (day_due fills the
// job and says whether there was one), else nothing until the rescan. A day
// read that failed is the same day again after the back-off (back_due), so
// with the days first one that keeps failing would hold off a game that
// kicked off for as long as it fails.
enum class RecapRead : uint8_t { kWait, kDay, kScan };
template<typename DayDue> RecapRead recap_next_read(bool rescan_due, DayDue &&day_due) {
  if (rescan_due)
    return RecapRead::kScan;
  return day_due() ? RecapRead::kDay : RecapRead::kWait;
}

// Game cards in one loop, later today and finals together, shared between
// the leagues shown. Two logos each, so 22 stays inside the 48-logo cache
// (four are kept pinned) and a loop does not download the same logos again
// every time round. The later-today cards come first, up to kRecapLaterCap,
// and the finals get the rest: 14 with a full eight.
static const size_t kRecapCap = 22;
static const size_t kRecapLaterCap = kPendingKeep;

// An epoch on the panel's clock. The panel has its own way to its time zone
// (ESPTime), the host tests have localtime_r.
using LocalTm = struct tm (*)(int64_t epoch);

// The panel's calendar day, counted like espn_day() from 1970-01-01.
inline int32_t panel_day(int64_t epoch, LocalTm local) {
  static constexpr int64_t kFirstDay = 26027;  // local_day() of 1970-01-01
  return (int32_t) (local_day(local(epoch)) - kFirstDay);
}

// The panel's day a final belongs to, to an owner: a night runs to 4 AM. At
// 1 AM tonight's finals are still today's, and in London last night's NBA
// games, on after midnight there, are yesterday's in the morning.
inline int32_t panel_night(int64_t epoch, LocalTm local) {
  return panel_day(epoch, local) - (local(epoch).tm_hour < 4 ? 1 : 0);
}

// "Today's", "Yesterday's", or the weekday: "Saturday's".
inline std::string recap_day_word(int32_t day, int32_t today) {
  static const char *const kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  if (day == today)
    return "Today's";
  if (day == today - 1)
    return "Yesterday's";
  int w = (int) (((int64_t) day + 4) % 7);  // 1970-01-01 was a Thursday
  if (w < 0)
    w += 7;
  return std::string(kDays[w]) + "'s";
}

// The league in a header: its kLeagues prefix ("NFL", "NHL"), and "college"
// for college football as before.
inline const char *recap_league_word(uint8_t league) {
  if (league == (uint8_t) League::NCAA)
    return "college";
  const LeagueInfo *l = league_info((League) league);
  return l != nullptr ? l->prefix : "";
}

// "Saturday's college scores": the day of a final in the panel's own time
// zone, not ESPN's day, which turns over at 11 PM in Hawaii and at 9 AM in
// London.
inline std::string recap_scores_text(uint8_t league, int32_t night, int64_t now, LocalTm local) {
  return recap_day_word(night, panel_night(now, local)) + " " + recap_league_word(league) + " scores";
}
inline std::string recap_final_text(const Final &f, int64_t now, LocalTm local) {
  return recap_scores_text(f.league, panel_night(f.kickoff_epoch, local), now, local);
}
// The header over a day's finals, the first `shown` of them. Far from the US
// one ESPN day has games of two of the panel's: the day most of them are of,
// the later one on a tie.
inline std::string recap_header(const RecapDay &d, int64_t now, LocalTm local, size_t shown = kRecapCap) {
  std::array<int32_t, kRecapCap> nights;
  size_t count = 0;
  for (const auto &f : d.finals)  // kRecapCap at most (recap_merge)
    if (count < std::min(shown, nights.size()))
      nights[count++] = panel_night(f.kickoff_epoch, local);
  int32_t best = d.day;
  std::ptrdiff_t most = 0;
  for (size_t i = 0; i < count; i++) {
    const std::ptrdiff_t n = std::count(nights.begin(), nights.begin() + count, nights[i]);
    if (n > most || (n == most && nights[i] > best)) {
      best = nights[i];
      most = n;
    }
  }
  return recap_scores_text(d.league, best, now, local);
}

// How a final score card's game ended, for its ticker: ESPN's words, "Final"
// without any. A match won on penalties says who won, since its score is
// level: "PSG win 4-3 on penalties", not "FT-Pens".
inline std::string recap_final_detail(const GameSnapshot &g) {
  if (shootout_decides(g))
    return soccer_final_text(g);
  return g.short_detail.empty() ? std::string("Final") : g.short_detail;
}

// The card before the games to come, by the day the first of them is on:
// ESPN's day can end after the panel's midnight.
inline const char *recap_later_header(const Pending &p, int64_t now, LocalTm local) {
  return panel_day(p.kickoff_epoch, local) > panel_day(now, local) ? "Tomorrow" : "Later today";
}

// The ticker under a game to come: "Later today's NHL games | Today 7:00 PM
// | ESPN+", or "Tomorrow's NBA games | Tomorrow 12:30 AM", with a tournament
// row's round after the header: "Later today's college games | Rose Bowl |
// Today 3:00 PM". header is the recap_later_header(), when the
// kickoff_label().
inline std::string recap_later_ticker(const Pending &p, const char *header, const std::string &when) {
  std::string out = std::string(header) + "'s " + recap_league_word(p.league) + " games | ";
  if (p.round[0] != '\0')
    out.append(p.round).append(" | ");
  out += when;
  if (!p.tv.empty())
    out += " | " + p.tv;
  return out;
}

// The Next card: "Next: BOS at NYR Thu 6:00 PM", or "Next: Thu 6:00 PM" when
// the matchup is not known.
inline std::string recap_next_text(const std::string &matchup, const std::string &when) {
  return "Next: " + (matchup.empty() ? std::string() : matchup + " ") + when;
}

// The Next card with a tournament row's round: "Rose Bowl", "TBD vs WAKE" and
// "Fri 7:00 PM", a line each. ESPN names some rounds for all their games
// ("FCS Quarterfinals"); the card is one game, and "Quarterfinals" is a
// letter wider than a 64-pixel line.
inline void recap_next_round_text(char *out, size_t size, const char *round, const char *matchup, const char *when) {
  static const char kFinals[] = "finals";
  size_t len = strlen(round);
  const size_t n = sizeof(kFinals) - 1;
  if (len > n && strcmp(round + len - n, kFinals) == 0)
    len--;
  snprintf(out, size, "%.*s\n%s%s%s", (int) len, round, matchup, matchup[0] != '\0' ? "\n" : "", when);
}

// "BOS at NYR", or "UVA vs NU" at a neutral site (a bowl, a tournament),
// where neither side is at home.
inline std::string recap_matchup(const Pending &p) {
  std::string away = p.away_abbr, home = p.home_abbr;
  if (college_hockey((League) p.league)) {
    detail::college_abbr(p.away_id, away);
    detail::college_abbr(p.home_id, home);
  }
  return away + (p.neutral ? " vs " : " at ") + home;
}

// Ranked games first (best rank on either side), then by kickoff, the way
// ESPN lists them. Games outside college football carry no rank and keep
// kickoff order.
inline void recap_sort(RecapList<Final> &finals) {
  recap_stable_sort(finals.begin(), finals.end(), [](const Final &a, const Final &b) {
    if (a.rank != b.rank)
      return a.rank < b.rank;
    return a.kickoff_epoch < b.kickoff_epoch;
  });
}

// Puts a day's finals and games to come into the list, replacing what it had
// for that league and day (a scan later the same day has more finals and
// fewer games to come), newest day first. A day keeps only what one loop
// could show; an empty day is not stored.
inline void recap_merge(RecapDays &days, RecapDay fresh) {
  for (auto it = days.begin(); it != days.end(); ++it) {
    if (it->league == fresh.league && it->day == fresh.day) {
      days.erase(it);
      break;
    }
  }
  if (fresh.finals.empty() && fresh.later.empty())
    return;
  recap_sort(fresh.finals);
  if (fresh.finals.size() > kRecapCap)
    fresh.finals.resize(kRecapCap);
  recap_stable_sort(fresh.later.begin(), fresh.later.end(), pending_before);
  if (fresh.later.size() > kRecapLaterCap)
    fresh.later.resize(kRecapLaterCap);
  auto at = days.begin();
  while (at != days.end() && (at->day > fresh.day || (at->day == fresh.day && at->league < fresh.league)))
    ++at;
  days.insert(at, std::move(fresh));
}

// Drops days a week old or more, and per league every day older than the
// ones that already make up kRecapMinFinals: a new game day pushes out the
// last one instead of piling up behind it. Games to come are only kept for
// the league's today. In place, newest first still: a kept day moves down
// over the dropped ones, so the list never takes a new block.
inline void recap_trim(RecapDays &days, int64_t now) {
  size_t have[kLeagueCount] = {};
  size_t kept = 0;
  for (size_t i = 0; i < days.size(); i++) {
    RecapDay &d = days[i];
    if (d.league >= kLeagueCount)
      continue;
    int32_t today = espn_day(now, d.league);
    if (today - d.day >= kRecapMaxDays || have[d.league] >= kRecapMinFinals)
      continue;
    if (d.day != today)
      RecapList<Pending>().swap(d.later);
    if (d.finals.empty() && d.later.empty())
      continue;
    have[d.league] += d.finals.size();
    if (kept != i)
      days[kept] = std::move(d);
    kept++;
  }
  days.erase(days.begin() + (std::ptrdiff_t) kept, days.end());
}

// Whose days to drop when the scan goes between college basketball's two
// lists: men's and women's both, even with one of them in the scan, since the
// other's days came from the old list too and can be picked again later. None
// while the scan has no college basketball.
inline LeagueMask recap_slate_leagues(const std::vector<League> &scan) {
  for (League l : scan)
    if (top25_slate_league(l))
      return league_bit(League::MCBB) | league_bit(League::WCBB);
  return 0;
}

// Drops every day of the leagues in mask, in place.
inline void recap_drop(RecapDays &days, LeagueMask mask) {
  size_t kept = 0;
  for (size_t i = 0; i < days.size(); i++) {
    if ((mask & league_bit(days[i].league)) != 0)
      continue;
    if (kept != i)
      days[kept] = std::move(days[i]);
    kept++;
  }
  days.erase(days.begin() + (std::ptrdiff_t) kept, days.end());
}

// Shares cap between the leagues one card at a time, round and round, until
// the cap is used up or no league has more: as even as it can be, and a
// league with fewer leaves the rest to the others. have[l] is what league l
// has to show; got[l] gets its share.
inline void recap_share(const size_t (&have)[kLeagueCount], size_t cap, size_t (&got)[kLeagueCount]) {
  for (size_t l = 0; l < kLeagueCount; l++)
    got[l] = 0;
  bool more = true;
  while (cap > 0 && more) {
    more = false;
    for (size_t l = 0; l < kLeagueCount && cap > 0; l++) {
      if (got[l] < have[l]) {
        got[l]++;
        cap--;
        more = true;
      }
    }
  }
}

// A scan's finals and games to come are today's: they replace what the list
// had for today, so the rotation fills up as games end and drops the ones
// that started, were postponed or canceled. read: the leagues ESPN answered
// for. A league it didn't answer for keeps its days, so a scan that failed
// for one league never empties it. Each league keeps only the games to come
// its share of a loop could show.
inline void recap_absorb(RecapDays &days, const FinalList &finals, const PendingList &pending, LeagueMask read,
                         int64_t now) {
  size_t have[kLeagueCount] = {}, keep[kLeagueCount];
  auto today = [now](const Pending &p) {
    return p.kickoff_epoch > now && espn_day(p.kickoff_epoch, p.league) == espn_day(now, p.league);
  };
  for (const auto &p : pending)
    if (p.league < kLeagueCount && today(p))
      have[p.league]++;
  recap_share(have, kRecapLaterCap, keep);
  for (uint8_t league = 0; league < kLeagueCount; league++) {
    RecapDay d;
    d.league = league;
    d.day = espn_day(now, league);
    for (const auto &f : finals)
      if (f.league == league)
        d.finals.push_back(f);
    // Best first already (parse_live_games), so the share is the best games.
    for (const auto &p : pending)
      if (p.league == league && d.later.size() < keep[league] && today(p))
        d.later.push_back(p);
    if (!d.finals.empty() || !d.later.empty() || (read & league_bit(league)) != 0)
      recap_merge(days, std::move(d));
  }
  recap_trim(days, now);
}

// A scan's next kickoff still ahead, 0 for none: the walk forward waits
// while there is one. ESPN can list a game as not started for a few minutes
// past its kickoff, and the scan's first kickoff is then behind us with
// other games still to come today, so fall back on the first kept game
// ahead.
inline int64_t recap_scan_next(int64_t next_kickoff, const PendingList &pending, int64_t now) {
  if (next_kickoff > now)
    return next_kickoff;
  int64_t best = 0;
  for (const auto &p : pending)
    if (p.kickoff_epoch > now && (best == 0 || p.kickoff_epoch < best))
      best = p.kickoff_epoch;
  return best;
}

// A league's finals held, from ESPN day `since` on.
inline size_t recap_count(const RecapDays &days, uint8_t league, int32_t since = INT32_MIN) {
  size_t n = 0;
  for (const auto &d : days)
    if (d.league == league && d.day >= since)
      n += d.finals.size();
  return n;
}

// LATER_HEADER is the "Later today" or "Tomorrow" card, LATER a game to come.
enum class RecapKind : uint8_t { HEADER, FINAL, NEXT, LATER_HEADER, LATER };

struct RecapCard {
  RecapKind kind{RecapKind::NEXT};
  uint8_t day{0};     // index into the day list
  // Index into that day's finals, or into its later list for LATER and
  // LATER_HEADER (the first game it heads). HEADER: how many finals follow.
  uint16_t final{0};
};

// How long each card stays up.
inline uint32_t recap_card_ms(RecapKind k) {
  switch (k) {
    case RecapKind::HEADER:
    case RecapKind::LATER_HEADER:
      return 4000;
    case RecapKind::FINAL:
    case RecapKind::LATER:
      return 7000;
    default:
      return 6000;
  }
}

// One loop of cards for the leagues in `leagues`:
// "Later today" and the games still to come at `now`, in kickoff order, with
// a header of their own for the ones past the panel's midnight; then
// per day a header and its finals; then the next kickoff when there is one
// and nothing is left today. The cap is shared evenly between the leagues
// that have cards, later today first; a day the cap leaves empty gets no
// header. Into out, in place of what it held: the panel keeps one list in
// PSRAM and reuses its block on every scan and walk read.
using RecapCards = PsVector<RecapCard>;

inline void recap_fill_cards(RecapCards &out, const RecapDays &days, LeagueMask leagues, bool have_next,
                             int64_t now, LocalTm local, size_t cap = kRecapCap) {
  out.clear();
  size_t later_have[kLeagueCount] = {}, final_have[kLeagueCount] = {};
  for (const auto &d : days) {
    if (d.league >= kLeagueCount || !(leagues & league_bit(d.league)))
      continue;
    final_have[d.league] += d.finals.size();
    for (const auto &p : d.later)
      if (p.kickoff_epoch > now)
        later_have[d.league]++;
  }
  size_t later_left[kLeagueCount], final_left[kLeagueCount];
  recap_share(later_have, std::min(cap, kRecapLaterCap), later_left);
  size_t used = 0;
  for (size_t l = 0; l < kLeagueCount; l++)
    used += later_left[l];
  recap_share(final_have, cap - used, final_left);

  // The later-today cards go in after their header, which comes out again
  // when there are none.
  out.push_back({RecapKind::LATER_HEADER, 0, 0});
  for (size_t i = 0; i < days.size(); i++) {
    const RecapDay &d = days[i];
    if (d.league >= kLeagueCount || !(leagues & league_bit(d.league)))
      continue;
    // Kept best first, so a league's share is its best games.
    for (size_t f = 0; f < d.later.size() && later_left[d.league] > 0; f++) {
      if (d.later[f].kickoff_epoch <= now)
        continue;  // under way, or over: the next scan has it
      out.push_back({RecapKind::LATER, (uint8_t) i, (uint16_t) f});
      later_left[d.league]--;
    }
  }
  recap_stable_sort(out.begin() + 1, out.end(), [&days](const RecapCard &a, const RecapCard &b) {
    return days[a.day].later[a.final].kickoff_epoch < days[b.day].later[b.final].kickoff_epoch;
  });
  const bool later = out.size() > 1;
  if (!later) {
    out.clear();
  } else {
    out[0] = {RecapKind::LATER_HEADER, out[1].day, out[1].final};
    auto day_of = [&](size_t i) { return panel_day(days[out[i].day].later[out[i].final].kickoff_epoch, local); };
    for (size_t i = out.size() - 1; i > 1; i--)
      if (day_of(i) != day_of(i - 1))
        out.insert(out.begin() + (std::ptrdiff_t) i, {RecapKind::LATER_HEADER, out[i].day, out[i].final});
  }
  for (size_t i = 0; i < days.size(); i++) {
    const RecapDay &d = days[i];
    if (d.league >= kLeagueCount || !(leagues & league_bit(d.league)))
      continue;
    size_t take = std::min(d.finals.size(), final_left[d.league]);
    if (take == 0)
      continue;
    out.push_back({RecapKind::HEADER, (uint8_t) i, (uint16_t) take});
    for (size_t f = 0; f < take; f++)
      out.push_back({RecapKind::FINAL, (uint8_t) i, (uint16_t) f});
    final_left[d.league] -= take;
  }
  if (have_next && !later)
    out.push_back({RecapKind::NEXT, 0, 0});
}

inline RecapCards recap_cards(const RecapDays &days, LeagueMask leagues, bool have_next, int64_t now, LocalTm local,
                              size_t cap = kRecapCap) {
  RecapCards out;
  recap_fill_cards(out, days, leagues, have_next, now, local, cap);
  return out;
}

}  // namespace espn
