// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Golf: the PGA Tour, the LPGA and the DP World Tour (ESPN's golf/eur) as
// leaderboard boards, read from the tour's scoreboard document (about
// 90-600 KB, a tenth of that gzipped) and shown between games as the top
// three in big type (golf_card). A tournament is not a game between two teams: the board is
// the top of the leaderboard, with the golfers the owner follows pinned
// into it wherever they stand. A favorite in a golf league is a golfer,
// named by ESPN athlete id (favorites carry league + id, and a tour's field
// changes every week, so golfers are not a table in teams.h). Pure, with
// no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "golf_scores.h"
#include "leagues.h"
#include "psram.h"
#include "score_strip.h"

namespace espn {

enum class GolfState : uint8_t { PRE, IN, POST };

constexpr uint8_t kGolfTopRows = 10;   // leaders kept from every read
constexpr uint8_t kGolfFavRows = 6;    // followed golfers kept past the top, at most
constexpr uint8_t kGolfRowsMax = kGolfTopRows + kGolfFavRows;
constexpr uint32_t kGolfEveryMs = 10u * 60 * 1000;  // from the end of one turn to the next
// While a round is being played the board is read again this often; a
// scoreboard read is the tour's whole document, so golf never polls at the
// ten-second pace of a game. ESPN calls the event in progress from the first
// tee time to the last putt, overnight and through a weather stop too, so
// between rounds the board is read every half hour. On the last day, with
// play complete, it stays at the live pace: a playoff starts within minutes
// and the final lands soon after. Between tournaments the board is read
// every few hours, and every half hour from kGolfLeadSecs before the next
// event's date. ESPN dates an event at midnight Eastern, and a first round
// in Australia tees off about nine hours before that.
constexpr uint32_t kGolfLiveReadMs = 5u * 60 * 1000;
constexpr uint32_t kGolfBreakReadMs = 30u * 60 * 1000;
constexpr uint32_t kGolfIdleReadMs = 6u * 60 * 60 * 1000;
constexpr uint32_t kGolfRetryMs = 5u * 60 * 1000;  // after a failed read
constexpr int64_t kGolfLeadSecs = 12LL * 60 * 60;
// A board is left off once its event ended more than this long ago: the
// last round of one week to the first of the next is four days. An event
// that hasn't started this long after its date is looked for at the slow
// pace again.
constexpr int64_t kGolfStaleSecs = 4LL * 24 * 60 * 60;
// A tournament in progress is left off when its last good read is older than
// this (a game was on, the screen was dark, the reads fail): the scores have
// moved on. Twice the slowest read pace of an event in progress.
constexpr int64_t kGolfOldSecs = 60LL * 60;

inline bool golf_league(League l) { return l == League::PGA || l == League::LPGA || l == League::EUR; }

// The board's slot on the panel: 0 PGA, 1 LPGA, 2 DP World Tour.
inline int golf_slot(League l) { return l == League::PGA ? 0 : l == League::LPGA ? 1 : l == League::EUR ? 2 : -1; }
inline League golf_slot_league(int slot) { return slot == 0 ? League::PGA : slot == 1 ? League::LPGA : League::EUR; }
constexpr int kGolfSlots = 3;

// A golfer no longer in the tournament (espn_parse_impl.h gone_). LEFT is a
// withdrawal or a disqualification; ESPN doesn't say which.
enum class GolfGone : uint8_t { NO, CUT, LEFT };

// "-11", "E", "+4"
inline void golf_par_text(char *out, size_t n, int to_par) {
  if (to_par == 0)
    snprintf(out, n, "E");
  else
    snprintf(out, n, "%+d", to_par);
}

struct GolfRow {
  uint16_t pos{0};       // the document's order: 1 is the leader
  uint16_t place{0};     // the place shown: golfers on the same score share one; 0 before a score
  bool tied{false};      // another golfer has the same place
  GolfGone gone{GolfGone::NO};
  uint32_t id{0};        // ESPN athlete id
  char name[24]{};       // ESPN's short name, "B. James"
  char last[16]{};       // the surname alone, for a narrow panel: "James"
  char score[6]{};       // the total as ESPN writes it: "-11", "E", "+4"; "" before a score
  char today[6]{};       // the current round's, the same way; "" when there is none yet
  uint8_t thru{0};       // holes finished in the current round, 0 when the document has none
  bool favorite{false};  // the owner follows this golfer
  bool in_playoff{false};  // in the playoff being played (GolfBoard::playoff), which lists no holes: thru stays 0
  // The country, each round to par and every hole's strokes (golf_scores.h),
  // as far as the document has them: the LPGA's and the DP World Tour's
  // list no holes.
  golf::GolfCompetitor scores{};
  // The place after rounds 1, 2 and 3 among the whole field, ties sharing
  // one (golf_scores.h GolfField); 0 before that round is done or when the
  // read didn't take the whole field.
  uint8_t after[3]{};
};

// The event's cut, from its leaderboard (golf_course.h GolfCut): the round
// it falls after (0 for an event with no cut), the score to par and whether
// ESPN has made it, not just projected it. tries counts the leaderboard
// reads made for it after the cut round (golf_cut_read_due).
struct GolfBoardCut {
  uint8_t round{0};
  int8_t score{0};
  bool made{false};
  uint8_t tries{0};
};

struct GolfBoard {
  bool valid{false};
  League league{League::PGA};
  GolfState state{GolfState::PRE};  // the tournament's: IN from the first round's start to the final
  bool round_live{false};           // a round is being played now (not overnight, not stopped for weather)
  bool round_done{false};           // the round is complete (not stopped part way through)
  bool playoff{false};              // ESPN counts a playoff as one more round
  char event[48]{};    // "World Wide Technology Championship"
  char detail[32]{};   // ESPN's word for where the event is: "Round 2 - In Progress", "Final"
  uint8_t round{0};    // the round in progress or last played, 0 when ESPN gives none
  int64_t start_epoch{0};
  int64_t end_epoch{0};  // the event's last day, for golf_fresh
  int64_t next_epoch{0};  // on a final kept between events: the next event's start
  int64_t read_epoch{0};  // the clock at the last good read
  uint16_t field{0};     // competitors in the document
  uint16_t lead_n{0};    // golfers in first place, the ones past the rows too
  uint32_t event_id{0};  // ESPN's id for the event, for its leaderboard read
  // From the event's leaderboard, read once an event (the scoreboard
  // document has no course): ESPN's id for the host course and how many
  // courses the event is played on, two at the RSM Classic. course_event
  // is the event they were read for, 0 until a read worked.
  uint32_t course_event{0};
  uint32_t course_id{0};
  uint8_t courses{0};
  GolfBoardCut cut;  // from the same read, for the golf moments' cut line
  PsVector<GolfRow> rows;  // the top of the board, then followed golfers, in position order
  // Every golfer of the read in the document's order, each one's surname,
  // and 1 for each one the board would mark CUT or OUT (gone), for the golf
  // moments (golf_moments.h): kept only when the read is asked to (Moments
  // on), else empty. About 18 KB for a full field, in PSRAM; the fetch fills
  // them and the main loop empties them once the moments are found.
  struct Name {
    char last[16];
  };
  PsVector<golf::GolfCompetitor> all;
  PsVector<Name> all_names;
  PsVector<uint8_t> all_gone;
};

// A golf score as ESPN writes it: "-11", "E" for level par, "+4", "-" or ""
// before a golfer has one. False for the last two.
inline bool golf_score(const char *text, int &out) {
  out = 0;
  if (text == nullptr || text[0] == '\0' || (text[0] == '-' && text[1] == '\0'))
    return false;
  if (text[0] == 'E' && text[1] == '\0')
    return true;
  char *end = nullptr;
  long n = strtol(text, &end, 10);
  if (end == text || *end != '\0' || n < -99 || n > 99)
    return false;
  out = (int) n;
  return true;
}

// Whether the board has anything to show: before an event starts ESPN lists
// the field in no order, level par or no score for everyone.
inline bool golf_scored(const GolfBoard &b) {
  return b.valid && b.state != GolfState::PRE && !b.rows.empty() && b.rows[0].score[0] != '\0';
}

// Up, its event not long over, and the scores of one in progress not old.
// With no clock nothing is fresh.
inline bool golf_fresh(const GolfBoard &b, int64_t now) {
  if (!golf_scored(b) || now <= 0 || (b.end_epoch != 0 && now - b.end_epoch > kGolfStaleSecs))
    return false;
  return b.state == GolfState::POST || now - b.read_epoch <= kGolfOldSecs;
}

// A good read at now replaces the board kept, except that a final stays up
// until it is stale or the next event has scores: ESPN drops a final for the
// next event, listed with no field or no scores, a day or two later. The
// next event's course, read with it, goes on the kept final too, so the
// next read carries it over rather than reading the leaderboard again
// every few hours until the first tee. Nothing draws a final's course.
// An answer with no events while a scored event is in play, not long past
// its end, is ESPN having a bad moment: the board stays, as old as its
// last read, so its scores still age and the next read comes at the
// round's pace rather than six hours on.
inline void golf_take(GolfBoard &kept, GolfBoard &&read, int64_t now) {
  if (read.event_id == 0 && read.event[0] == '\0' && kept.state == GolfState::IN && golf_scored(kept) &&
      (kept.end_epoch == 0 || now - kept.end_epoch <= kGolfStaleSecs))
    return;
  if (!golf_scored(read) && kept.state == GolfState::POST && golf_scored(kept)) {
    kept.next_epoch = read.start_epoch;
    if (read.course_event != 0) {
      kept.course_event = read.course_event;
      kept.course_id = read.course_id;
      kept.courses = read.courses;
      kept.cut = read.cut;
    }
  } else {
    kept = std::move(read);
  }
  kept.read_epoch = now;
}

// The leaderboard read for the course comes in round 1 or before, when
// there is no cut yet, so it is read once more after the cut round is over:
// on each board read of that event until ESPN has made the cut, at most
// kGolfCutTries times (an event whose cut never comes, a week cut short by
// weather). False before the event's first course read has worked, which
// reads the cut too.
// Only a cut after the second round counts: the moments compare 36 hole
// totals with it, so a cut made later (a 54 hole cut) is never read for.
constexpr uint8_t kGolfCutTries = 4;
constexpr uint8_t kGolfCutRound = 2;
inline bool golf_cut_read_due(const GolfBoard &b) {
  if (b.event_id == 0 || b.course_event != b.event_id)
    return false;
  const GolfBoardCut &c = b.cut;
  if (c.round != kGolfCutRound || c.made || c.tries >= kGolfCutTries)
    return false;
  return b.round > c.round || (b.round == c.round && b.round_done) || b.state == GolfState::POST;
}

// Whether the read for the cut goes ahead, counted as one of its tries. One
// the job has no time left for is never sent, so it uses none and comes with
// the next board read. A read that starts always counts, one stopped at the
// job's limit too, so a slow link still ends after kGolfCutTries.
inline bool golf_cut_try(GolfBoard &b, bool time_up) {
  if (time_up)
    return false;
  b.cut.tries++;
  return true;
}

// Takes a leaderboard read that worked. A read again for the cut that comes
// back without a course or a cut round (a block ESPN left out) keeps what
// the first read found, so the course stays and the cut is still read.
inline void golf_course_read_done(GolfBoard &b, uint32_t course_id, uint8_t courses, GolfBoardCut cut) {
  const bool again = b.course_event == b.event_id;
  if (!again || course_id != 0) {
    b.course_id = course_id;
    b.courses = courses;
  }
  if (again && cut.round == 0)
    cut.round = b.cut.round;
  b.course_event = b.event_id;
  b.cut = cut;
}

// Whether the last read for the cut went without ESPN making it: the panel
// stops reading for it, and the cut line film doesn't play this week.
inline bool golf_cut_gave_up(const GolfBoard &b) {
  return b.cut.round == kGolfCutRound && !b.cut.made && b.cut.tries >= kGolfCutTries;
}

// Whether a tour's read may start now, off the Golf page's own gap rule
// (page_reads: the page up, between ESPN's reads). Otherwise it waits for a
// gap before the board's next read (board_in_ms, strip_quiet_ms_) as the
// ticker's day read does, so it doesn't push a live poll back. paused: a
// picked page or a dark screen; side_wait: the board's own read goes first.
inline bool golf_read_may_start(bool page_reads, bool paused, bool side_wait, uint32_t board_in_ms) {
  return page_reads || (!paused && !side_wait && board_in_ms >= kStripGapMs);
}
// Whether the main loop stops a tour's read in flight, called on each loop
// while it runs; decided once, when the board's own read comes due
// (board_in_ms 0; decided carries it from loop to loop). Stopped only if its
// answer is arriving then (arriving): stopping frees the connection for the
// board's read. A read still waiting on its first byte then holds the board
// back either way, so it runs to its end and is kept, rather than thrown
// away when its answer starts. A stopped read is read again at the next gap,
// not counted as failed. Never the Golf page's own reads (page_read), which
// have the weather's longer gap. Once only (cut_before: the last try was
// stopped): a link too slow for the gap still gets the tour read, rather
// than starting it again at every gap.
inline bool golf_read_stop(bool &decided, uint32_t board_in_ms, bool page_read, bool cut_before, bool arriving) {
  if (decided || board_in_ms != 0)
    return false;
  decided = true;
  return !page_read && !cut_before && arriving;
}

// When a tour's board is read again, from its last read.
inline uint32_t golf_read_ms(const GolfBoard &b) {
  const int64_t now = b.read_epoch;
  if (!b.valid || now <= 0)
    return kGolfIdleReadMs;
  if (b.state == GolfState::IN) {
    const int64_t over = now - b.end_epoch;
    const bool last_day = b.end_epoch != 0 && over >= 0 && over < 24 * 60 * 60;
    return b.round_live || (b.round_done && last_day) ? kGolfLiveReadMs : kGolfBreakReadMs;
  }
  const int64_t start = b.state == GolfState::PRE ? b.start_epoch : b.next_epoch;
  if (start == 0 || now > start + kGolfStaleSecs)
    return kGolfIdleReadMs;
  const int64_t until = start - kGolfLeadSecs - now;
  if (until >= (int64_t) (kGolfIdleReadMs / 1000))
    return kGolfIdleReadMs;
  return until * 1000 <= (int64_t) kGolfBreakReadMs ? kGolfBreakReadMs : (uint32_t) (until * 1000);
}

// "PGA R2": where the event stands; a playoff reads "PGA PLAYOFF", a final "PGA
// FINAL", and before the first round just the tour.
constexpr size_t kGolfHead = 24;
inline void golf_header(const GolfBoard &b, char (&out)[kGolfHead]) {
  const LeagueInfo *l = league_info(b.league);
  const char *tour = l != nullptr ? l->prefix : "GOLF";
  if (b.state == GolfState::POST)
    snprintf(out, sizeof(out), "%s FINAL", tour);
  else if (b.playoff)
    snprintf(out, sizeof(out), "%s PLAYOFF", tour);
  else if (b.round > 0)
    snprintf(out, sizeof(out), "%s R%u", tour, (unsigned) b.round);
  else
    snprintf(out, sizeof(out), "%s", tour);
}

// ---- The card between games ------------------------------------------------
//
// The top three's text and the turns they're shown in; golf_card_look.h
// draws them. A golfer the owner follows who is below the top three
// takes the third row every other kGolfSwapMs, each in turn, so a turn
// lasts until every one of them has come up once (at least kGolfTurnMs).
// A turn is a run of steps: one step of kGolfTurnMs with nobody to bring
// in, else steps of kGolfSwapMs, the third row the leaders' on even steps
// and a followed golfer's on odd ones.
constexpr uint8_t kGolfCardLines = 3;
constexpr uint32_t kGolfTurnMs = 6u * 1000;
constexpr uint32_t kGolfSwapMs = 1500;

// The colours of the beta lab's golf boards, shared with the golf page.
constexpr uint32_t kGolfWhite = 0xE1E1E1, kGolfDim = 0x5A5A5A, kGolfGold = 0xFFB000, kGolfRed = 0xFF2828,
                   kGolfBlue = 0x468CFF;
// A followed golfer's own colour, by their place in the favorites
inline constexpr uint32_t kGolferColours[5] = {0xFF7800, 0x00C8FF, 0xFF3CC8, 0x8CFF3C, 0xFFE63C};

// A total or a round to par: red under, white level, blue over (a TV board's
// black for over can't show on LEDs).
inline uint32_t golf_score_rgb(int to_par) { return to_par < 0 ? kGolfRed : to_par > 0 ? kGolfBlue : kGolfWhite; }

// Followed golfers on the board below the top three, the ones that take
// turns in the third row.
inline uint32_t golf_card_extras(const GolfBoard &b) {
  uint32_t n = 0;
  for (size_t i = kGolfCardLines; i < b.rows.size(); i++)
    n += b.rows[i].favorite ? 1 : 0;
  return n;
}
inline uint32_t golf_card_steps(const GolfBoard &b) {
  const uint32_t e = golf_card_extras(b);
  return e == 0 ? 1 : (2 * e > kGolfTurnMs / kGolfSwapMs ? 2 * e : kGolfTurnMs / kGolfSwapMs);
}
inline uint32_t golf_card_step_ms(const GolfBoard &b) { return golf_card_extras(b) == 0 ? kGolfTurnMs : kGolfSwapMs; }

// The row on line `line` (0 to 2) at step `step`, nullptr past the board.
inline const GolfRow *golf_card_row(const GolfBoard &b, uint32_t step, uint8_t line) {
  const uint32_t e = golf_card_extras(b);
  if (line + 1 == kGolfCardLines && e != 0 && step % 2 == 1) {
    uint32_t want = (step / 2) % e;
    for (size_t i = kGolfCardLines; i < b.rows.size(); i++)
      if (b.rows[i].favorite && want-- == 0)
        return &b.rows[i];
  }
  return line < b.rows.size() ? &b.rows[line] : nullptr;
}

// A row as the card shows it. A single panel has room for the place in the
// small font and five letters of the name; a wide one for "T10" and seven.
struct GolfCardLine {
  char place[5]{};  // "1", "T2", "CUT"; a single panel drops the T
  char name[8]{};   // the surname's first part, upper case: NEERGAA
  char score[5]{};  // "-14", "E", "+3"; "-" before a score; CUT or OUT on a single panel
  uint32_t place_rgb{kGolfDim};
  uint32_t name_rgb{kGolfWhite};
  uint32_t score_rgb{kGolfWhite};
};

// The surname up to a hyphen or a slash (Neergaard-Petersen, a pair's
// "Smalley/S") in capitals, at most `max` letters, without a space it would
// end on (Varner III).
inline void golf_card_name(const GolfRow &r, size_t max, char (&out)[8]) {
  size_t n = 0;
  for (const char *p = r.last[0] != '\0' ? r.last : r.name; *p != '\0' && *p != '-' && *p != '/' && n < max && n < 7; p++)
    out[n++] = (*p >= 'a' && *p <= 'z') ? (char) (*p - 'a' + 'A') : *p;
  while (n > 0 && out[n - 1] == ' ')
    n--;
  out[n] = '\0';
}

struct GolfCardText {
  GolfCardLine line[kGolfCardLines];
  uint8_t n{0};
  // Where the names start: 28 px on a wide display; 11 on a single panel,
  // or 16 when a place of three figures is up, with a letter less.
  uint8_t name_x{11};
};

// The card at step `step`. follow: the ESPN ids the owner follows in this
// tour, in the favorites' order, for each one's colour.
inline void golf_card(const GolfBoard &b, uint32_t step, bool wide, const uint32_t *follow, size_t nfollow,
                      GolfCardText &out) {
  out = GolfCardText{};
  bool long_place = false;
  for (uint8_t i = 0; i < kGolfCardLines; i++) {
    const GolfRow *r = golf_card_row(b, step, i);
    if (r == nullptr)
      break;
    GolfCardLine &l = out.line[out.n++];
    const bool gone = r->gone != GolfGone::NO;
    if (gone)
      snprintf(l.place, sizeof(l.place), "%s", wide ? (r->gone == GolfGone::CUT ? "CUT" : "OUT") : "");
    else if (r->place == 0)
      snprintf(l.place, sizeof(l.place), "-");
    else
      snprintf(l.place, sizeof(l.place), "%s%u", wide && r->tied ? "T" : "", (unsigned) (r->place % 10000));
    long_place = long_place || strlen(l.place) >= 3;
    l.place_rgb = !gone && r->place == 1 ? kGolfGold : kGolfDim;
    if (r->favorite) {
      for (size_t k = 0; follow != nullptr && k < nfollow; k++)
        if (follow[k] == r->id)
          l.name_rgb = kGolferColours[k % 5];
    }
    int to_par = 0;
    if (gone && !wide) {
      snprintf(l.score, sizeof(l.score), "%s", r->gone == GolfGone::CUT ? "CUT" : "OUT");
      l.score_rgb = kGolfDim;
    } else if (golf_score(r->score, to_par)) {
      snprintf(l.score, sizeof(l.score), "%.4s", r->score);
      l.score_rgb = golf_score_rgb(to_par);
    } else {
      snprintf(l.score, sizeof(l.score), "-");
      l.score_rgb = kGolfDim;
    }
  }
  out.name_x = wide ? 28 : long_place ? 16 : 11;
  const size_t chars = wide ? 7 : long_place ? 4 : 5;
  for (uint8_t i = 0; i < out.n; i++)
    golf_card_name(*golf_card_row(b, step, i), chars, out.line[i].name);
}

// The tour the next turn shows: of the fresh ones the panel follows (bit
// per slot), the one after last, so the tours take turns. -1 for none.
inline int golf_next(uint8_t ready, int last) {
  for (int k = 1; k <= kGolfSlots; k++) {
    int s = (last + k + kGolfSlots) % kGolfSlots;
    if (ready & (1u << s))
      return s;
  }
  return -1;
}

// Whether a read's followed golfers (by ESPN athlete id) are the tour's
// followed golfers now, in any order. A golfer followed or dropped while the
// read ran makes them differ: that board pins the old list, so the tour
// reads again on its next turn rather than at its next scheduled read.
inline bool golf_same_favs(const uint32_t *read, size_t read_n, const uint32_t *now, size_t now_n) {
  if (read_n != now_n)
    return false;
  for (size_t i = 0; i < now_n; i++) {
    bool found = false;
    for (size_t k = 0; k < read_n && !found; k++)
      found = read[k] == now[i];
    if (!found)
      return false;
  }
  return true;
}

}  // namespace espn
