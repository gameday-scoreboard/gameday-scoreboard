// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the golf page (firmware/pages/golf.yaml) draws, one frame at a time,
// into its canvas: the leaderboard made big (the race, how they got here,
// movers today; golf_spotlight.h, golf_spotlight_big.h, golf_broadcast.h and golf_race_draw.h
// paint their pixels) and your golfer's scorecard (golf_scorecard.h,
// golf_scorecard_draw.h), taken in turn by Director as the owner picked
// them. The text goes into the same
// canvas in the panel's Spleen fonts (pixel_font.h), so a frame is one
// picture: the host tests check it and tools can save it.
//
// The component keeps the boards (golf.h); this file turns one into a frame.
// What the read doesn't give yet (a golfer's country, places after each
// round, hole scores) comes in GolfExtra and the card when it has it, and
// the page does without: a grey flag, no climb chart, a dash for places
// moved, the four rounds in place of the holes.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <strings.h>

#include "golf.h"
#include "golf_broadcast.h"
#include "golf_coursemap.h"
#include "golf_coursemap_draw.h"
#include "golf_films.h"
#include "golf_films_draw.h"
#include "golf_flags.h"
#include "golf_hole_gen.h"
#include "golf_holecam.h"
#include "golf_holecam_draw.h"
#include "golf_holes.h"
#include "golf_moments.h"
#include "golf_shots.h"
#include "golf_race.h"
#include "golf_race_draw.h"
#include "golf_scorecard.h"
#include "golf_scorecard_draw.h"
#include "golf_settings.h"
#include "golf_spotlight.h"
#include "golf_spotlight_big.h"
#include "pixel_font.h"
#include "sport_turn.h"

// Built for size, as the F1 page is: ten small frames a second don't need
// the speed, and the flash is scarce.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// ---- Pixels and words ------------------------------------------------------

using GolfCanvas = ::golf::RaceCanvas;
// The scenes have layouts for 128 x 64 and smaller, the 256 x 64 strip and
// the 128 x 128 square. Three panels side by side (192 x 64) get a picture
// their own size too: the 128 x 64 scene on the left and the leaders in a
// 64 px column beside it (golf_side_column).
inline bool golf_fills_screen(int w, int h) { return w >= 192 || h >= 128; }
inline bool golf_side_column(int w, int h) { return w >= 192 && w < 256 && h < 128; }
constexpr int kGolfColumnRows = 7;  // golfers in the side column, 9 px apart

// Your golfer on the strip: the place starts at x 124 in the 24 px letters
// and the round and hole lines sit after it, at x 168, or 4 px past a
// place of four characters (T100 is 48 px wide), still clear of a total
// of three characters right-aligned from x 220.
inline int golf_strip_round_x(int place_w) { return 124 + place_w + 4 > 168 ? 124 + place_w + 4 : 168; }
// F16 and F24 are F8 and F12 at twice the size, each pixel a 2 x 2 block,
// for the bigger screens: no more font data in the flash.
enum class GolfFont : uint8_t { F8, F12, F16, F24 };

// The design mockup's colours (the beta lab's golf experiment); the board's
// own (kGolfWhite to kGolfBlue, kGolferColours, golf_score_rgb) are golf.h's.
constexpr uint32_t kGolfUp = 0x3CDC5A, kGolfNumber = 0x464646, kGolfRule = 0x323232;

inline int golf_cell_w(GolfFont f) {
  return f == GolfFont::F8 ? 5 : f == GolfFont::F12 ? 6 : f == GolfFont::F16 ? 10 : 12;
}
inline int golf_text_w(const char *s, GolfFont f = GolfFont::F8) { return (int) strlen(s) * golf_cell_w(f); }

inline void golf_glyph(GolfCanvas &c, int x, int y, char ch, uint32_t rgb, GolfFont f) {
  if (ch < kPixelFontFirst || ch > kPixelFontLast)
    ch = '?';
  const int i = ch - kPixelFontFirst;
  const bool small = f == GolfFont::F8 || f == GolfFont::F16;
  const int z = f == GolfFont::F16 || f == GolfFont::F24 ? 2 : 1;
  const uint8_t *rows = small ? kSpleen5x8[i] : kSpleen6x12[i];
  const int h = small ? 8 : 12, w = small ? 5 : 6;
  for (int r = 0; r < h; r++)
    for (int k = 0; k < w; k++)
      if (rows[r] & (0x80 >> k))
        for (int dy = 0; dy < z; dy++)
          for (int dx = 0; dx < z; dx++)
            c.put(x + k * z + dx, y + r * z + dy, rgb);
}

// A line of text with its top left at (x, y)
inline void golf_text(GolfCanvas &c, int x, int y, const char *s, uint32_t rgb, GolfFont f = GolfFont::F8) {
  for (; *s != '\0'; s++, x += golf_cell_w(f))
    golf_glyph(c, x, y, *s, rgb, f);
}
// ... ending at `right`
inline void golf_text_r(GolfCanvas &c, int right, int y, const char *s, uint32_t rgb, GolfFont f = GolfFont::F8) {
  golf_text(c, right - golf_text_w(s, f), y, s, rgb, f);
}
// ... centred on cx
inline void golf_text_c(GolfCanvas &c, int cx, int y, const char *s, uint32_t rgb, GolfFont f = GolfFont::F8) {
  golf_text(c, cx - golf_text_w(s, f) / 2, y, s, rgb, f);
}

inline void golf_fill(GolfCanvas &c, int x0, int y0, int x1, int y1, uint32_t rgb) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      c.put(x, y, rgb);
}

// Upper case, at most `max` characters
inline void golf_upper(char *out, size_t n, const char *s, size_t max) {
  size_t o = 0;
  for (; s != nullptr && *s != '\0' && o < max && o + 1 < n; s++)
    out[o++] = (*s >= 'a' && *s <= 'z') ? (char) (*s - 'a' + 'A') : *s;
  out[o] = '\0';
}

// The line under an event to come: "STARTS THU DEC 10". The day is ESPN's,
// not the panel's: ESPN dates an event at midnight Eastern (04:00Z or
// 05:00Z), which west of Eastern is still the evening before. Four hours
// before it is the same calendar day in UTC in summer and in winter.
inline void golf_starts_text(char *out, size_t n, int64_t start) {
  struct tm lt {};
  const time_t at = (time_t) (start - 4 * 3600);
  gmtime_r(&at, &lt);
  char raw[24];
  strftime(raw, sizeof(raw), "STARTS %a %b %e", &lt);
  size_t o = 0;
  for (size_t i = 0; raw[i] != '\0' && o + 1 < n; i++) {
    const char ch = (char) toupper((unsigned char) raw[i]);
    if (ch == ' ' && (o == 0 || out[o - 1] == ' '))
      continue;  // %e pads with a space
    out[o++] = ch;
  }
  out[o] = '\0';
}

// The place as the board shows it: "3", "T3", "CUT", "OUT", "-"
inline void golf_place_text(char *out, size_t n, uint16_t place, bool tied, GolfGone gone = GolfGone::NO) {
  if (gone != GolfGone::NO)
    snprintf(out, n, "%s", gone == GolfGone::CUT ? "CUT" : "OUT");
  else if (place == 0)
    snprintf(out, n, "-");
  else
    snprintf(out, n, "%s%u", tied ? "T" : "", (unsigned) place);
}

// Words centred on up to `max_lines` lines from y, broken at spaces.
// Returns the y under the last line.
inline int golf_wrap(GolfCanvas &c, int y, const char *words, GolfFont f, uint32_t rgb, int max_lines) {
  const int per = c.w / golf_cell_w(f);
  const int lh = f == GolfFont::F8 ? 9 : f == GolfFont::F12 ? 13 : f == GolfFont::F16 ? 18 : 26;
  const char *p = words;
  for (int line = 0; line < max_lines && p != nullptr && *p != '\0'; line++) {
    while (*p == ' ')
      p++;
    int len = (int) strlen(p);
    if (len > per) {
      int cut = per;
      while (cut > 0 && p[cut] != ' ')
        cut--;
      len = cut > 0 ? cut : per;
    }
    char buf[40];
    snprintf(buf, sizeof(buf), "%.*s", len < (int) sizeof(buf) - 1 ? len : (int) sizeof(buf) - 1, p);
    golf_text_c(c, c.w / 2, y, buf, rgb, f);
    y += lh;
    p += len;
  }
  return y;
}

// ---- What the page is told -------------------------------------------------

// What the read gives about a golfer beyond the board's row, when it gives
// it. Every field may be unknown.
struct GolfExtra {
  uint32_t id{0};
  char country[4]{};  // ESPN's flag code, "eng"; "" for none (a grey box)
  uint8_t after[3]{};  // place after rounds 1, 2 and 3; 0 unknown
  uint8_t round_start{0};  // place when the round being played started; 0 unknown
  int8_t rounds[4]{::golf::kNotPlayed, ::golf::kNotPlayed, ::golf::kNotPlayed, ::golf::kNotPlayed};  // each round to par
};

struct GolfPageIn {
  const GolfBoard *board{nullptr};
  const GolfExtra *extra{nullptr};
  uint8_t nextra{0};
  const uint32_t *follow{nullptr};  // this tour's followed golfers, in favorites order (their colours)
  uint8_t nfollow{0};
  // Your golfer's round hole by hole and the strokes on each hole (by hole
  // number), when the read has them; the four rounds instead when not.
  const ::golf::CardRound *card{nullptr};
  const uint8_t *card_strokes{nullptr};
  uint32_t card_id{0};  // whose round card is
  uint8_t scenes{kGolfAllScenes};
  uint8_t look{0};  // the owner's golflook (golf_look_now)
  uint32_t now_ms{0};
  // The course map's holes, painted once per event a few tiles a frame:
  // w x h pixels, the screen's size, the caller owns (PSRAM on the panel).
  // Null: no map.
  uint16_t *map_bg{nullptr};
  // The hole cam's two backgrounds, the hole and the green close-up, each
  // the cam area's size (the screen less its 8 px header: 128 x 56 on 128 x
  // 64, 256 x 56, 128 x 120): painted a few rows a frame when a replay
  // starts. Null: no hole cam.
  uint16_t *cam_hole_bg{nullptr};
  uint16_t *cam_green_bg{nullptr};
  // A message instead of everything: "GOLF" / "Loading the leaderboard",
  // or before an event its name and when it starts.
  const char *msg_title{""};
  const char *msg_sub{""};
  // The moments' films cut in over the scenes (golfmoments on)
  bool moments{true};
};

// What the page puts up for the tours it reads: a board, or one of the
// messages. The board is a tour read at least once (valid), whatever its
// next read's schedule; a board the golf card would leave off (golf_fresh)
// gives the message for where its event stands instead.
enum class GolfPageShow : uint8_t {
  BOARD,     // slot's board
  STARTS,    // an event to come: name (none for "GOLF") and start
  NONE,      // no tournament this week
  LOADING,   // no tour read yet
  RETRYING,  // the reads fail, or an event in progress hasn't been read for an hour
  NO_CLOCK,  // nothing is fresh before the clock is set
};
struct GolfPagePick {
  GolfPageShow show{GolfPageShow::LOADING};
  int slot{-1};               // the tour picked, -1 when none is read
  const char *name{nullptr};  // STARTS: the event's name, nullptr for the next one after a final
  int64_t start{0};           // STARTS: its start
};
// A board whose event should be under way, not read for an hour: scores in
// progress gone old, or an event (or the next one after a final) past its
// start that the last read still had to come. Its reads are failing, and
// the board's day on screen may be gone, so the page says it's trying again.
inline bool golf_page_behind(const GolfBoard &b, int64_t now) {
  if (!b.valid || now - b.read_epoch <= kGolfOldSecs)
    return false;
  if (b.end_epoch != 0 && now - b.end_epoch > kGolfStaleSecs) {
    // Its last day long gone. Only the next event after a final can still
    // be due.
    return golf_scored(b) && b.state == GolfState::POST && b.next_epoch != 0 && now >= b.next_epoch &&
           now - b.next_epoch <= kGolfStaleSecs;
  }
  if (golf_scored(b))
    return b.state != GolfState::POST;
  return b.event[0] != '\0' && b.start_epoch != 0 && now >= b.start_epoch;
}

// The message for a tour with no fresh board and none it is trying again
// for: an event to come, by name, or the next one after a kept final, with
// no name; else none this week.
inline void golf_page_message(const GolfBoard &b, int64_t now, GolfPagePick &p) {
  p.name = nullptr;
  p.start = 0;
  if (golf_scored(b) && b.state != GolfState::POST) {
    p.show = GolfPageShow::NONE;  // its last day long gone, and ESPN never sent the final
  } else if (golf_scored(b)) {
    // A final kept past its four days: the next event, when ESPN named one
    p.show = b.next_epoch > now - kGolfStaleSecs && b.next_epoch != 0 ? GolfPageShow::STARTS : GolfPageShow::NONE;
    p.start = b.next_epoch;
  } else if (b.event[0] != '\0' && b.start_epoch != 0) {
    p.show = GolfPageShow::STARTS;
    p.name = b.event;
    p.start = b.start_epoch;
  } else {
    p.show = GolfPageShow::NONE;
  }
}

// boards and failed are kGolfSlots long, by golf_slot(); slots are the
// page's tours as bits. Of the tours read: a round being played first, then
// an event in progress, then one over (fresh boards only), then a tour the
// page is trying again for (golf_page_behind), then an event to come, the
// one that starts first; a tour whose followed golfer brings the page up
// (golf_on_for) before one that only has a followed golfer on its board, done
// or cut, and that before one without; then the tours' order.
inline GolfPagePick golf_page_pick(const GolfBoard *boards, const bool *failed, uint8_t slots, bool clock,
                                   int64_t now) {
  GolfPagePick p;
  if (!clock) {
    p.show = GolfPageShow::NO_CLOCK;
    return p;
  }
  int best_rank = -1;
  int64_t best_start = 0;
  bool any_failed = false;
  for (int s = 0; s < kGolfSlots; s++) {
    if (!(slots & (1u << s)))
      continue;
    any_failed = any_failed || failed[s];
    const GolfBoard &b = boards[s];
    if (!b.valid)
      continue;
    int rank = 0;
    int64_t start = 0;
    if (golf_fresh(b, now)) {
      rank = b.state == GolfState::POST ? 3 : b.round_live ? 5 : 4;
    } else if (golf_page_behind(b, now)) {
      rank = 2;  // trying again beats another tour's old final
    } else {
      // An event to come on one tour beats "No tournament this week" on another
      GolfPagePick m;
      golf_page_message(b, now, m);
      if (m.show == GolfPageShow::STARTS) {
        rank = 1;
        start = m.start;
      }
    }
    constexpr int kStarts = 3;  // an event to come, whoever is on its board
    rank *= 3;
    for (const auto &r : b.rows)
      if (r.favorite && rank != kStarts) {
        rank += golf_on_for(b) ? 2 : 1;
        break;
      }
    if (rank > best_rank || (rank == kStarts && best_rank == kStarts && start < best_start)) {
      p.slot = s;
      best_rank = rank;
      best_start = start;
    }
  }
  if (p.slot < 0) {
    p.show = any_failed ? GolfPageShow::RETRYING : GolfPageShow::LOADING;
    return p;
  }
  const GolfBoard &b = boards[p.slot];
  if (golf_fresh(b, now)) {
    p.show = GolfPageShow::BOARD;
  } else if (golf_page_behind(b, now)) {
    p.show = GolfPageShow::RETRYING;
  } else {
    golf_page_message(b, now, p);
  }
  return p;
}

// ---- What the page keeps between frames ------------------------------------

// One golfer of a read, as the race compares two reads. The words are kept
// for a golfer who has dropped off the board since.
struct GolfSeen {
  uint32_t id{0};
  int16_t total{0};
  uint16_t place{0};
  bool tied{false};
  uint8_t hole{0};  // golf_card_hole_no
  uint8_t thru{0};
  char last[16]{};
  char today[6]{};
  char country[4]{};
};

// ---- The moments' films ----------------------------------------------------

// One moment as its film needs it: the names and numbers copied out of the
// read, which is let go once the moments are found. About 150 bytes.
struct GolfFilmCue {
  ::golf::Film film{::golf::Film::kCount};
  float dur{0};       // seconds it plays: the film's length, a playoff without its winner shorter
  uint32_t at_ms{0};  // when the read found it
  uint32_t id{0};     // the golfer (a hole), else the first at the top
  char name[16]{};    // their surname
  uint8_t round{0}, hole{0}, strokes{0}, par{0};
  uint16_t yards{0};
  int16_t total{::espn::golf::kNoTotal};  // the golfer's total after the hole, else the top's
  uint8_t place{0}, place_before{0};
  bool tied{false}, tied_before{false};
  int8_t margin{-1};
  uint8_t thru{0};
  uint8_t ntop{0};  // golfers at the top, up to 4
  uint32_t top_id[4]{};
  char top[4][14]{};
  int8_t cut{::espn::golf::kNoCut};
  uint8_t made{0};
  // The cut line's five rows: surname and 36 hole total, an empty name for none
  char cut_name[::espn::golf::kCutRows][14]{};
  int16_t cut_total[::espn::golf::kCutRows]{};
  char event[24]{};
  League league{League::PGA};  // the tour whose read found it: it plays only over that tour's board
};

constexpr uint8_t kFilmQueue = 3;          // films waiting behind the one playing
constexpr uint32_t kFilmStaleMs = 180000;  // a film not started 3 minutes after its read is dropped

inline const char *golf_film_name(::golf::Film f) {
  switch (f) {
    case ::golf::Film::kHoleInOne:
      return "hole in one";
    case ::golf::Film::kNewLeader:
      return "new leader";
    case ::golf::Film::kCutLine:
      return "cut line";
    case ::golf::Film::kPlayoff:
      return "playoff";
    case ::golf::Film::kEagle:
      return "eagle";
    case ::golf::Film::kBackNine:
      return "back nine";
    case ::golf::Film::kBirdiePutt:
      return "birdie putt";
    default:
      return "none";
  }
}


struct GolfPageState {
  int64_t read_epoch{-1};  // the read `now` is from
  int league{-1};
  char event[48]{};
  GolfSeen now[kGolfRowsMax]{};
  uint8_t nnow{0};
  GolfSeen before[kGolfRowsMax]{};  // the read before, for the race's change
  uint8_t nbefore{0};
  uint16_t ntop{0}, ntop_before{0};  // golfers in first place in each, on the board or not
  // Each read's round for the Broadcast bar ("ROUND 4", "FINAL"), and whether it was being played
  char word[12]{}, word_before[12]{};
  bool live{false}, live_before{false};
  // Who stands where in the race, as places in `now` and
  // `before` (golf_order).
  uint8_t order[kGolfRowsMax]{};
  uint8_t order_before[kGolfRowsMax]{};
  bool change{false};   // the last read moved somebody, and the race hasn't played it
  bool playing{false};  // this turn of the race plays it
  // The change came with the board up, in any look but the big screens' table: the
  // rows of the read before stay on until the turn that plays it.
  bool held{false};
  GolfScene scene{GolfScene::COUNT};  // COUNT: a message is up
  GolfPageLook look{GolfPageLook::AUTO};      // the look on screen, AUTO before the first frame
  uint32_t since_ms{0};  // the scene's turn began
  uint32_t frame{0};
  // The movers' ticker shows one of its parts a turn: the turns counted,
  // and the scene turn and board loop the last one was in.
  uint8_t ticker_turn{0};
  uint32_t ticker_since{0};
  uint16_t ticker_loop{0};
  // The course map: whose holes are in map_bg, how many are painted
  // (kMapHoles + 1 once done), and when each drawn golfer moved onto the
  // hole they're on, for how far along it their dot is.
  uint32_t map_key{0};
  uint8_t map_painted{0};
  // The par each made-up tile was painted with, 0 for one drawn as a par 4
  // before its par was known; such a tile is painted again once it is.
  uint8_t map_pars[::golf::kMapHoles]{};
  bool map_guessed{false};
  int16_t map_w{0};
  struct OnHole {
    uint32_t id;
    uint8_t hole;
    uint32_t since_ms;
  };
  OnHole on_hole[kGolfRowsMax]{};
  // The hole cam: the replay being shown (whose hole, its plan and
  // timeline, about 1.5 KB), how far its backgrounds are painted, and when
  // its clock started.
  ::golf::CamScene cam{};
  uint32_t cam_key{0};
  uint32_t cam_id{0};
  int cam_step{0};
  bool cam_painted{false};
  uint32_t cam_t0{0};
  // The moments: the film playing (film kCount for none) and when it
  // started, and the ones waiting behind it.
  GolfFilmCue film{};
  uint32_t film_ms{0};
  GolfFilmCue film_q[kFilmQueue]{};
  uint8_t nfilm{0};
};

// The film for one moment of read b (whose whole field is still in b.all).
// False for a moment with no film.
// The playoff winner's id for the moments, or null. ESPN names no winner the
// read keeps: once the event is final after a playoff, the field's first (ESPN
// lists it by position) won it. The final's status says "Final", not
// "Playoff", so the playoff is the one the moments already saw (seen).
inline const char *golf_playoff_winner(const GolfBoard &b, bool seen) {
  if (b.state != GolfState::POST || !(b.playoff || seen) || b.all.empty())
    return nullptr;
  return b.all[0].id.data();
}

// The cut for the moments: the score ESPN made after the second round, or
// none while it is only projected, not sent or made after another round, so
// the cut line plays once the cut is made.
inline int8_t golf_moments_cut(const GolfBoard &b) {
  return b.cut.made && b.cut.round == kGolfCutRound ? b.cut.score : ::espn::golf::kNoCut;
}

// The last read a tour's moments' memory learned from: ESPN's event id, 0 for
// none, millis() when it landed and whether a round was being played.
struct GolfMomentsSeen {
  uint32_t event{0};
  uint32_t ms{0};
  bool live{false};
};

// Before a read's moments are found: whether this read only learns the field
// and fires nothing. A read of another event, by ESPN's event id, starts the
// memory over. An id, not the name: the same event a year on keeps its name.
// A read of the same event too long after the last one the memory saw (the
// screen was dark, another page was picked) keeps the memory, so a cut or a
// playoff already seen stays seen, but what happened in between is old and
// doesn't play as new. Too long is three missed reads when a round was being
// played at either end of the gap, else an hour.
constexpr uint32_t kGolfMomentsLiveGapMs = 3 * kGolfLiveReadMs;
constexpr uint32_t kGolfMomentsGapMs = 2 * kGolfBreakReadMs;
inline bool golf_moments_event(::espn::golf::GolfMomentState &st, GolfMomentsSeen &seen, uint32_t event_id, bool live,
                               uint32_t now_ms) {
  const bool same = event_id == seen.event;
  const uint32_t gap = live || seen.live ? kGolfMomentsLiveGapMs : kGolfMomentsGapMs;
  const bool fresh = same && seen.ms != 0 && now_ms - seen.ms <= gap;
  seen.event = event_id;
  seen.ms = now_ms == 0 ? 1 : now_ms;
  seen.live = live;
  if (fresh)
    return false;
  if (same)
    st.primed = false;
  else
    ::espn::golf::reset_golf_moments(st);
  return true;
}

inline bool golf_film_cue(const ::espn::golf::GolfMoment &m, const GolfBoard &b, uint32_t now_ms, GolfFilmCue &q) {
  using K = ::espn::golf::GolfMomentKind;
  using ::golf::Film;
  q = GolfFilmCue{};
  switch (m.kind) {
    case K::kHoleInOne:
      q.film = Film::kHoleInOne;
      break;
    case K::kEagle:
      q.film = Film::kEagle;
      break;
    case K::kBirdiePutt:
      q.film = Film::kBirdiePutt;
      break;
    case K::kNewLeader:
      q.film = Film::kNewLeader;
      break;
    case K::kCutLine:
      q.film = Film::kCutLine;
      break;
    case K::kBackNine:
      q.film = Film::kBackNine;
      break;
    case K::kPlayoff:
    case K::kPlayoffWinner:
      q.film = Film::kPlayoff;
      break;
    default:
      return false;
  }
  q.at_ms = now_ms == 0 ? 1 : now_ms;
  q.dur = ::golf::film_duration(q.film);
  // A playoff starting has no winner yet: the walk-in and practice swings only
  if (m.kind == K::kPlayoff)
    q.dur = ::golf::film_spec(Film::kPlayoff).start[::golf::kPlayoffTrophy];
  const int n = (int) b.all.size();
  auto id_of = [&](int16_t i) -> uint32_t {
    return i >= 0 && i < n ? (uint32_t) strtoul(b.all[i].id.data(), nullptr, 10) : 0;
  };
  auto name_of = [&](int16_t i, char *out, size_t len) {
    if (i >= 0 && i < (int) b.all_names.size())
      snprintf(out, len, "%s", b.all_names[i].last);
  };
  q.round = m.round != 0 ? m.round : b.round;
  q.league = b.league;
  snprintf(q.event, sizeof(q.event), "%s", strncmp(b.event, "The ", 4) == 0 ? b.event + 4 : b.event);
  if (m.golfer >= 0) {
    q.id = id_of(m.golfer);
    name_of(m.golfer, q.name, sizeof(q.name));
    q.hole = m.hole;
    q.strokes = m.strokes;
    q.par = m.par;
    q.yards = m.yards;
    q.total = m.total_after;
    q.place = m.place_after;
    q.tied = m.tied_after;
    q.place_before = m.place_before;
    q.tied_before = m.tied_before;
  }
  q.ntop = m.top_count < 4 ? m.top_count : 4;
  for (int i = 0; i < q.ntop; i++) {
    q.top_id[i] = id_of(m.top[i]);
    name_of(m.top[i], q.top[i], sizeof(q.top[i]));
  }
  if (m.golfer < 0 && q.ntop > 0) {
    q.id = q.top_id[0];
    snprintf(q.name, sizeof(q.name), "%s", q.top[0]);
    q.total = m.total;
  }
  q.margin = m.margin;
  q.thru = m.thru;
  q.cut = m.cut;
  q.made = m.made;
  if (m.kind == K::kCutLine) {
    for (int i = 0; i < ::espn::golf::kCutRows; i++) {
      name_of(m.rows[i], q.cut_name[i], sizeof(q.cut_name[i]));
      q.cut_total[i] = m.row_total[i];
    }
  }
  return q.film != Film::kCount && (q.id != 0 || q.film == Film::kCutLine || q.film == Film::kBackNine);
}

// Queues a film behind the one playing; a full queue keeps the ones it has.
// How much a film matters when the queue is full: a playoff over an ace,
// over a lead change, over your golfer's birdie or the cut line, over
// anyone's eagle, over the back nine. A Sunday read can find three eagles
// on a par 5 and a new leader at once (the RSM replay's 15th).
inline uint8_t golf_film_rank(::golf::Film f) {
  using ::golf::Film;
  switch (f) {
    case Film::kPlayoff:
      return 6;
    case Film::kHoleInOne:
      return 5;
    case Film::kNewLeader:
      return 4;
    case Film::kBirdiePutt:
    case Film::kCutLine:
      return 3;
    case Film::kEagle:
      return 2;
    default:
      return 1;
  }
}

// Queues a film, the page up or not: golf_film_direct plays it if the page is
// back within kFilmStaleMs. Films already too old to play make room first,
// since nothing takes them out while the page is down. When the queue is
// still full, it takes the place of the least of the queued ones (the latest
// of those that tie) if it matters more, and goes to the back; otherwise it's
// dropped.
inline void golf_film_push(GolfPageState &ps, const GolfFilmCue &q) {
  uint8_t kept = 0;
  for (uint8_t i = 0; i < ps.nfilm; i++) {
    if (q.at_ms - ps.film_q[i].at_ms > kFilmStaleMs)
      continue;
    if (kept != i)
      ps.film_q[kept] = ps.film_q[i];
    kept++;
  }
  ps.nfilm = kept;
  if (ps.nfilm < kFilmQueue) {
    ps.film_q[ps.nfilm++] = q;
    return;
  }
  uint8_t least = 0;
  for (uint8_t i = 1; i < ps.nfilm; i++)
    if (golf_film_rank(ps.film_q[i].film) <= golf_film_rank(ps.film_q[least].film))
      least = i;
  if (golf_film_rank(q.film) <= golf_film_rank(ps.film_q[least].film))
    return;
  for (uint8_t i = least; i + 1 < ps.nfilm; i++)
    ps.film_q[i] = ps.film_q[i + 1];
  ps.film_q[ps.nfilm - 1] = q;
}

// A film is on the page, or waits and will play once the page is up: a switch
// away would cut it off, and golf_stays keeps Golf on for it (sport_turn.h).
// One golf_film_direct would drop doesn't count: too old, or from a tour other
// than the one the page shows (pick).
inline bool golf_film_on(const GolfPageState &ps, uint32_t now_ms, const GolfPagePick &pick) {
  if (ps.film.film != ::golf::Film::kCount && (float) (now_ms - ps.film_ms) / 1000.0f < ps.film.dur)
    return true;
  if (pick.show != GolfPageShow::BOARD)
    return false;
  for (uint8_t i = 0; i < ps.nfilm; i++)
    if (now_ms - ps.film_q[i].at_ms <= kFilmStaleMs && golf_slot(ps.film_q[i].league) == pick.slot)
      return true;
  return false;
}

// Whether a moment found in a read of tour `slot` is queued: not while
// another tour's board is on screen. A film draws over the shown board's
// leaders, so another tour's new leader would play over the wrong names.
// With no board up yet (this read may be the one that brings it), it's
// queued, and golf_film_direct checks the tour again when it would start.
inline bool golf_film_for_shown(int slot, const GolfPagePick &pick) {
  return !(pick.show == GolfPageShow::BOARD && pick.slot != slot);
}


// The page select moved to or from Golf because the panel did it (the
// boot's restore), not somebody's pick: pages/golf.yaml's callback skips it.
struct GolfPageFlags {
  bool own_change{false};
};
inline GolfPageFlags &golf_page_flags() {
  static GolfPageFlags f;
  return f;
}

constexpr float kGolferTurn = ::golf::kCardDuration;  // your golfer's turn, seconds
constexpr float kBoardShortLoop = ::golf::kRaceEnd + (::golf::kBoardLoop - ::golf::kClimbEnd);  // with no climb

namespace detail {

inline const GolfExtra *golf_extra(const GolfPageIn &in, uint32_t id) {
  for (uint8_t i = 0; in.extra != nullptr && i < in.nextra; i++)
    if (in.extra[i].id == id)
      return &in.extra[i];
  return nullptr;
}

inline const GolfRow *golf_row_of(const GolfBoard &b, uint32_t id) {
  for (const GolfRow &r : b.rows)
    if (r.id == id)
      return &r;
  return nullptr;
}

// The followed golfer's colour, or 0 for a golfer nobody follows
inline uint32_t golf_follow_rgb(const GolfPageIn &in, uint32_t id) {
  for (uint8_t i = 0; in.follow != nullptr && i < in.nfollow; i++)
    if (in.follow[i] == id)
      return kGolferColours[i % 5];
  return 0;
}

// A row the race and the movers can draw: still in, with a score
inline bool golf_drawable(const GolfRow &r) { return r.gone == GolfGone::NO && r.score[0] != '\0'; }

// A golfer in the read before, kept in the race's order
struct GolfStood {
  uint32_t id;
  int16_t total;
};

// The race's order: by total and place, and golfers level on both
// by who has stood there longest, so a golfer keeps the leader's strip until
// somebody passes them or their own score gets worse, however ESPN lists the
// tie. The ones who just got there go after them: up from below first, then
// down from above, then new to the board.
inline void golf_order(GolfPageState &ps, const GolfStood *stood, uint8_t nstood) {
  uint8_t came[kGolfRowsMax], rank[kGolfRowsMax];
  for (uint8_t i = 0; i < ps.nnow; i++) {
    came[i] = 3;
    rank[i] = i;
    for (uint8_t k = 0; k < nstood; k++) {
      const GolfStood &w = stood[k];
      if (w.id != ps.now[i].id)
        continue;
      came[i] = ps.now[i].total == w.total ? 0 : ps.now[i].total < w.total ? 1 : 2;
      rank[i] = k;
    }
  }
  auto ahead = [&](uint8_t a, uint8_t b) {
    const GolfSeen &x = ps.now[a], &y = ps.now[b];
    if (x.total != y.total)
      return x.total < y.total;
    if (x.place != y.place)
      return x.place < y.place;  // a playoff's winner is first, the golfers they beat second
    return came[a] != came[b] ? came[a] < came[b] : rank[a] < rank[b];
  };
  for (uint8_t i = 0; i < ps.nnow; i++) {
    uint8_t j = i;
    for (; j > 0 && ahead(i, ps.order[j - 1]); j--)
      ps.order[j] = ps.order[j - 1];
    ps.order[j] = i;
  }
}

// Whether a read leaves the table as `now` has it: the same golfers on it, and
// nobody on another score or place. A golfer under it may come or go, as one
// does when a favorite is added or dropped.
inline bool golf_same_scores(const GolfPageState &ps, const GolfBoard &b) {
  const uint8_t top = ps.nnow < kGolfTableRows ? ps.nnow : kGolfTableRows;
  uint8_t n = 0, on = 0;
  uint16_t first = 0;
  for (const GolfRow &r : b.rows) {
    int total = 0;
    if (!golf_drawable(r) || !golf_score(r.score, total) || n >= kGolfRowsMax)
      continue;
    n++;
    first += r.place == 1 ? 1 : 0;
    uint8_t k = 0;
    while (k < ps.nnow && ps.now[ps.order[k]].id != r.id)
      k++;
    if (k < ps.nnow) {
      const GolfSeen &s = ps.now[ps.order[k]];
      if (s.total != total || s.place != r.place)
        return false;
      on += k < top ? 1 : 0;
    } else if (top < kGolfTableRows || total <= ps.now[ps.order[top - 1]].total) {
      return false;  // new, and on the table
    }
  }
  return on == top && ps.ntop == (b.lead_n > first ? b.lead_n : first);
}

// Takes a new read into the state: the read before becomes `before`, and a
// change in anybody's total waits for the race's next turn. A new event or
// tour starts over.
inline void golf_take_read(GolfPageState &ps, const GolfBoard &b) {
  if (b.read_epoch == ps.read_epoch && (int) b.league == ps.league)
    return;
  const bool same = (int) b.league == ps.league && strcmp(b.event, ps.event) == 0;
  ps.read_epoch = b.read_epoch;
  ps.league = (int) b.league;
  snprintf(ps.event, sizeof(ps.event), "%s", b.event);
  // A second read while a change waits, or one with the same scores while it
  // plays (a favorites edit asks for one): the rows it starts from stay `before`
  const bool plays = same && ps.playing && !ps.change && golf_same_scores(ps, b);
  const bool waits = same && ps.change;
  // Who got to a score first goes by the last read, whatever `before` is kept
  GolfStood stood[kGolfRowsMax];
  uint8_t nstood = same ? ps.nnow : 0;
  for (uint8_t i = 0; i < nstood; i++)
    stood[i] = {ps.now[ps.order[i]].id, ps.now[ps.order[i]].total};
  if (!waits && !plays) {
    memcpy(ps.before, ps.now, sizeof(ps.now));
    memcpy(ps.order_before, ps.order, sizeof(ps.order));
    ps.nbefore = same ? ps.nnow : 0;
    ps.ntop_before = ps.ntop;
    memcpy(ps.word_before, ps.word, sizeof(ps.word));
    ps.live_before = ps.live;
  }
  ps.live = b.round_live;
  if (b.state == GolfState::POST)
    snprintf(ps.word, sizeof(ps.word), "FINAL");
  else if (b.playoff)
    snprintf(ps.word, sizeof(ps.word), "PLAYOFF");
  else if (b.round > 0)
    snprintf(ps.word, sizeof(ps.word), "ROUND %u", (unsigned) b.round);
  else
    ps.word[0] = '\0';
  ps.nnow = 0;
  uint16_t first = 0;
  for (const GolfRow &r : b.rows) {
    int total = 0;
    if (!golf_drawable(r) || !golf_score(r.score, total) || ps.nnow >= kGolfRowsMax)
      continue;
    GolfSeen &s = ps.now[ps.nnow++];
    s.id = r.id;
    s.total = (int16_t) total;
    s.place = r.place;
    s.tied = r.tied;
    s.hole = golf_card_hole_no(b, r);
    s.thru = r.thru;
    snprintf(s.last, sizeof(s.last), "%s", r.last);
    snprintf(s.today, sizeof(s.today), "%s", r.today);
    memcpy(s.country, r.scores.country.data(), sizeof(s.country) - 1);
    s.country[sizeof(s.country) - 1] = '\0';
    first += r.place == 1 ? 1 : 0;
  }
  ps.ntop = b.lead_n > first ? b.lead_n : first;
  // A read that takes a waiting change back takes its order back too
  bool undone = waits && ps.nnow == ps.nbefore;
  for (uint8_t i = 0; i < ps.nnow && undone; i++) {
    uint8_t k = 0;
    while (k < ps.nbefore && ps.before[k].id != ps.now[i].id)
      k++;
    undone = k < ps.nbefore && ps.before[k].total == ps.now[i].total && ps.before[k].place == ps.now[i].place;
  }
  if (undone) {
    nstood = ps.nbefore;
    for (uint8_t i = 0; i < nstood; i++)
      stood[i] = {ps.before[ps.order_before[i]].id, ps.before[ps.order_before[i]].total};
  }
  golf_order(ps, stood, nstood);
  // A change: somebody else in one of the top places (a playoff's winner and
  // a withdrawal change no total), a tie for the lead that grows or shrinks,
  // or a new total
  const uint8_t top = ps.nnow < kGolfTableRows ? ps.nnow : kGolfTableRows;
  const uint8_t top_before = ps.nbefore < kGolfTableRows ? ps.nbefore : kGolfTableRows;
  bool moved = ps.nbefore > 0 && (top != top_before || ps.ntop != ps.ntop_before);
  for (uint8_t i = 0; i < top && i < top_before; i++)
    moved = moved || ps.now[ps.order[i]].id != ps.before[ps.order_before[i]].id;
  for (uint8_t i = 0; i < ps.nnow; i++)
    for (uint8_t k = 0; k < ps.nbefore; k++)
      if (ps.before[k].id == ps.now[i].id && ps.before[k].total != ps.now[i].total)
        moved = true;
  ps.change = moved && !plays;
}

// Whether the newest read still has a golfer among those the race can draw
inline bool golf_still_in(const GolfPageState &ps, uint32_t id) {
  for (uint8_t i = 0; i < ps.nnow; i++)
    if (ps.now[i].id == id)
      return true;
  return false;
}

// The first `most` golfers of the read on screen, for the board's parts after
// the race; a golfer the newest read no longer lists has no name to draw.
inline size_t golf_shown(const GolfPageIn &in, const GolfPageState &ps, const GolfSeen **out, size_t most) {
  const GolfSeen *seen = ps.held ? ps.before : ps.now;
  size_t n = 0;
  for (uint8_t i = 0; i < (ps.held ? ps.nbefore : ps.nnow) && n < most; i++)
    if (golf_row_of(*in.board, seen[i].id) != nullptr)
      out[n++] = &seen[i];
  return n;
}

// The climb chart needs the top five's places after rounds 1 to 3, so it
// shows from the fourth round on.
inline bool golf_climb_ready(const GolfPageIn &in, const GolfPageState &ps) {
  if (in.board == nullptr || (in.board->round < 4 && in.board->state != GolfState::POST))
    return false;
  const GolfSeen *seen[::golf::kClimbGolfers]{};
  const size_t n = golf_shown(in, ps, seen, ::golf::kClimbGolfers);
  if (n < 2)
    return false;
  for (size_t i = 0; i < n; i++) {
    const GolfExtra *e = golf_extra(in, seen[i]->id);
    if (e == nullptr || e->after[0] == 0 || e->after[1] == 0 || e->after[2] == 0)
      return false;
  }
  return true;
}

inline float golf_board_loop(const GolfPageIn &in, const GolfPageState &ps) {
  return golf_climb_ready(in, ps) ? ::golf::kBoardLoop : kBoardShortLoop;
}

// The followed golfer your golfer shows: the first one with a score who is
// still in the tournament. When they're all out, the first of those.
inline const GolfRow *golf_your_golfer(const GolfPageIn &in) {
  if (in.board == nullptr)
    return nullptr;
  const GolfRow *out = nullptr;
  for (uint8_t i = 0; in.follow != nullptr && i < in.nfollow; i++) {
    const GolfRow *r = golf_row_of(*in.board, in.follow[i]);
    if (r == nullptr || r->score[0] == '\0')
      continue;
    if (r->gone == GolfGone::NO)
      return r;
    if (out == nullptr)
      out = r;
  }
  return out;
}

inline bool golf_course_fits(const GolfPageIn &in);
constexpr float kCourseTurn = 12.0f;  // the course map's turn, seconds
inline const GolfRow *golf_cam_subject(const GolfPageIn &in);
inline float golf_cam_turn(const GolfPageState &ps);

inline bool golf_scene_fits(const GolfPageIn &in, const GolfPageState &ps, GolfScene s) {
  if (s == GolfScene::BOARD)
    return ps.nnow > 0;
  if (s == GolfScene::GOLFER)  // the PGA Tour's alone carries hole-by-hole scores
    return in.board != nullptr && in.board->league == League::PGA && golf_your_golfer(in) != nullptr;
  if (s == GolfScene::COURSE)  // somebody drawn is out on a hole
    return golf_course_fits(in);
  if (s == GolfScene::HOLECAM)  // a hole played that the read has the strokes for
    return in.cam_hole_bg != nullptr && in.cam_green_bg != nullptr && golf_cam_subject(in) != nullptr;
  return false;
}

inline float golf_turn_s(const GolfPageIn &in, const GolfPageState &ps, GolfScene s) {
  switch (s) {
    case GolfScene::BOARD:
      return golf_board_loop(in, ps);
    case GolfScene::COURSE:
      return kCourseTurn;
    case GolfScene::HOLECAM:
      return golf_cam_turn(ps);
    default:
      return kGolferTurn;
  }
}

// Director: the scene up now. A turn runs its length (one loop of the
// board, the scorecard's 8 s), then the next picked scene that has
// something to show takes over; one alone starts its turn again. With
// nothing picked to show, the board does.
inline void golf_direct(GolfPageState &ps, const GolfPageIn &in) {
  const uint32_t now = in.now_ms == 0 ? 1 : in.now_ms;
  const uint8_t n = (uint8_t) GolfScene::COUNT;
  const bool up = ps.scene != GolfScene::COUNT;
  const bool fits = up && (in.scenes & (1u << (uint8_t) ps.scene)) && golf_scene_fits(in, ps, ps.scene);
  if (fits && (float) (now - ps.since_ms) / 1000.0f < golf_turn_s(in, ps, ps.scene))
    return;
  GolfScene next = GolfScene::COUNT;
  const uint8_t from = up ? (uint8_t) ps.scene : n - 1;
  for (uint8_t k = 1; k <= n && next == GolfScene::COUNT; k++) {
    const GolfScene s = (GolfScene) ((from + k) % n);
    if ((in.scenes & (1u << (uint8_t) s)) && golf_scene_fits(in, ps, s))
      next = s;
  }
  if (next == GolfScene::COUNT && golf_scene_fits(in, ps, GolfScene::BOARD))
    next = GolfScene::BOARD;
  ps.scene = next;
  ps.since_ms = now;
  if (next == GolfScene::BOARD) {
    ps.playing = ps.change;
    ps.change = ps.held = false;
  }
}

// The event's name in capitals without a leading "The"
inline void golf_event_name(char *out, size_t n, const GolfBoard &b) {
  golf_upper(out, n, strncasecmp(b.event, "The ", 4) == 0 ? b.event + 4 : b.event, sizeof(b.event));
}

// "RSM CLASSIC R4": the event's name in capitals without a leading "The",
// cut to fit, then the round's word.
inline void golf_event_head(char *out, size_t n, const GolfBoard &b, int max_chars) {
  char word[12];
  if (b.state == GolfState::POST)
    snprintf(word, sizeof(word), "FINAL");
  else if (b.playoff)
    snprintf(word, sizeof(word), "PLAYOFF");
  else if (b.round > 0)
    snprintf(word, sizeof(word), "R%u", (unsigned) b.round);
  else
    word[0] = '\0';
  char up[48];
  golf_event_name(up, sizeof(up), b);
  golf_cut_words(up, max_chars - (int) strlen(word) - (word[0] != '\0' ? 1 : 0));
  snprintf(out, n, "%s%s%s", up, up[0] != '\0' && word[0] != '\0' ? " " : "", word);
}

inline void golf_head_bar(GolfCanvas &c, const char *left, const char *right, uint32_t lrgb = kGolfGold,
                        uint32_t rrgb = kGolfWhite) {
  golf_fill(c, 0, 0, c.w - 1, 7, 0);
  golf_text(c, 1, 0, left, lrgb);
  if (right != nullptr && right[0] != '\0')
    golf_text_r(c, c.w, 0, right, rrgb);
}

inline const ::golf::Flag *golf_flag_of(const GolfPageIn &in, uint32_t id) {
  const GolfExtra *e = golf_extra(in, id);
  return e != nullptr ? ::golf::find_flag(e->country) : nullptr;
}

// ---- The race --------------------------------------------------------------

// A golfer the Spotlight race draws: their row in this read, as this read and
// the one before have them (the same twice with no change to play), and their
// slot in each, `below` for one under the lanes.
struct GolfSpotPick {
  const GolfRow *row;
  const GolfSeen *was, *now;
  uint8_t slot_was, slot_now;
};

// The first `below` golfers of this read, and of the read before while the
// change between them waits or plays, into out (room for twice `below`). While
// it waits, the rows stand as the turn that plays it opens.
inline size_t golf_spot_picks(const GolfPageIn &in, const GolfPageState &ps, uint8_t below, GolfSpotPick *out) {
  const bool both = ps.held || ps.playing;
  size_t n = 0;
  for (uint8_t j = 0; j < ps.nnow && n < 2u * below; j++) {
    const GolfSeen &now = ps.now[ps.order[j]];
    const GolfRow *r = golf_row_of(*in.board, now.id);
    if (r == nullptr)
      continue;
    // Their slot in the read before, among the golfers still playing on this one
    const GolfSeen *was = both ? nullptr : &now;
    uint8_t slot = both ? 0 : j;
    for (uint8_t k = 0; was == nullptr && k < ps.nbefore; k++) {
      const GolfSeen &w = ps.before[ps.order_before[k]];
      if (w.id == now.id)
        was = &w;
      else
        slot += golf_still_in(ps, w.id) ? 1 : 0;
    }
    const uint8_t slot_was = was != nullptr && slot < below ? slot : below;
    const uint8_t slot_now = ps.held ? slot_was : j < below ? j : below;
    if (slot_now < below || slot_was < below)
      out[n++] = GolfSpotPick{r, was != nullptr ? was : &now, ps.held && was != nullptr ? was : &now, slot_was, slot_now};
  }
  return n;
}

inline GolfCardCanvas golf_card_canvas(const GolfCanvas &c) {
  GolfCardCanvas cv;
  cv.px = c.px;
  cv.w = c.w;
  cv.h = c.h;
  cv.stride = c.stride > 0 ? c.stride : c.w;
  return cv;
}

// A 128 x 64 or 64 x 64 screen's race (golf_spotlight.h): the top three.
inline void golf_spotlight(GolfCanvas &c, const GolfPageIn &in, const GolfPageState &ps, float t) {
  const size_t letters = c.w >= 128 ? 7 : 5;
  auto card_row = [&](const GolfSeen &s, const GolfRow &r) {
    GolfCardRow o;
    o.id = s.id;
    o.to_par = (int8_t) s.total;
    o.scored = true;
    o.tied = s.tied;
    golf_card_hole_text(s.hole, o.hole);
    char place[8], score[8];
    golf_place_text(place, sizeof(place), s.place, s.tied);
    snprintf(o.text.place, sizeof(o.text.place), "%.4s", place);
    o.text.place_rgb = s.place == 1 ? kGolfGold : kGolfDim;
    golf_card_name(r, letters, o.text.name);
    const uint32_t mine = golf_follow_rgb(in, s.id);
    o.text.name_rgb = mine != 0 ? mine : kGolfWhite;
    golf_par_text(score, sizeof(score), s.total);
    snprintf(o.text.score, sizeof(o.text.score), "%.4s", score);
    o.text.score_rgb = golf_score_rgb(s.total);
    return o;
  };
  GolfSpotPick picks[2 * kGolfSpotBelow];
  GolfSpotRow rows[2 * kGolfSpotBelow];
  const size_t n = golf_spot_picks(in, ps, kGolfSpotBelow, picks);
  for (size_t i = 0; i < n; i++) {
    rows[i].was = card_row(*picks[i].was, *picks[i].row);
    rows[i].now = card_row(*picks[i].now, *picks[i].row);
    rows[i].slot_was = picks[i].slot_was;
    rows[i].slot_now = picks[i].slot_now;
  }
  GolfCardCanvas cv = golf_card_canvas(c);
  golf_spotlight_draw(cv, rows, n, t);
}

// A bigger screen's (golf_spotlight_big.h): the top six.
inline void golf_spotlight_big(GolfCanvas &c, const GolfPageIn &in, const GolfPageState &ps, float t) {
  auto side = [](const GolfSeen &s) {
    GolfSpotSide o;
    o.total = s.total;
    o.hole = s.hole;
    o.thru = s.thru;
    o.first = s.place == 1;
    char place[8];
    golf_place_text(place, sizeof(place), s.place, s.tied);
    snprintf(o.place, sizeof(o.place), "%.4s", place);
    snprintf(o.today, sizeof(o.today), "%s", s.today);
    return o;
  };
  GolfSpotPick picks[2 * kGolfSpotBigBelow];
  GolfSpotBigRow rows[2 * kGolfSpotBigBelow];
  const size_t n = golf_spot_picks(in, ps, kGolfSpotBigBelow, picks);
  for (size_t i = 0; i < n; i++) {
    golf_upper(rows[i].name, sizeof(rows[i].name), picks[i].now->last, sizeof(rows[i].name));
    rows[i].mine = golf_follow_rgb(in, picks[i].now->id);
    rows[i].was = side(*picks[i].was);
    rows[i].now = side(*picks[i].now);
    rows[i].slot_was = picks[i].slot_was;
    rows[i].slot_now = picks[i].slot_now;
  }
  GolfCardCanvas cv = golf_card_canvas(c);
  golf_spotlight_big_draw(cv, rows, n, t);
}

// The Broadcast table (golf_broadcast.h): the top of this read, and of the
// read before while the change between them plays. On a smaller screen the
// last row goes to a golfer you follow who is further down, when none of
// yours is on the rows. A read that lands with
// the table up waits, the old rows on, for the turn that plays it.
inline void golf_broadcast(GolfCanvas &c, const GolfPageIn &in, const GolfPageState &ps, float t) {
  const bool old = (ps.change || ps.playing) && ps.nbefore > 0;
  auto table = [&](GolfTable &o, const GolfSeen *seen, const uint8_t *order, uint8_t n, uint16_t tied,
                   const char *word, bool live) {
    o.rows = golf_table_rows(c.w, c.h);
    o.n = n < o.rows ? n : o.rows;
    uint8_t last = o.n > 0 ? order[o.n - 1] : 0;
    bool mine = o.rows == kGolfTableRows;
    for (uint8_t i = 0; i < n && !mine; i++) {
      mine = golf_follow_rgb(in, seen[order[i]].id) != 0;
      if (mine && i >= o.n)
        last = order[i];
    }
    o.tied = tied;
    snprintf(o.word, sizeof(o.word), "%s", word);
    o.live = live;
    for (uint8_t i = 0; i < o.n; i++) {
      const GolfSeen &s = seen[i + 1 == o.n ? last : order[i]];
      GolfTableRow &r = o.row[i];
      r.id = s.id;
      r.total = s.total;
      r.thru = s.thru;
      r.first = s.place == 1;
      char place[8];
      golf_place_text(place, sizeof(place), s.place, s.tied);
      snprintf(r.place, sizeof(r.place), "%.4s", place);
      golf_upper(r.name, sizeof(r.name), s.last, sizeof(r.name));
      snprintf(r.today, sizeof(r.today), "%s", s.today);
      r.mine = golf_follow_rgb(in, s.id);
      r.flag = ::golf::find_flag(s.country);
      for (uint8_t k = 0; old && k < ps.nbefore; k++)
        r.changed = r.changed || (ps.before[k].id == s.id && ps.before[k].total != s.total);
    }
  };
  GolfTable now, was;
  table(now, ps.now, ps.order, ps.nnow, ps.ntop, ps.word, ps.live);
  // Another event or tour in a turn that was playing a change has no read before it
  if (old)
    table(was, ps.before, ps.order_before, ps.nbefore, ps.ntop_before, ps.word_before, ps.live_before);
  char event[sizeof(GolfBoard::event)];
  golf_event_name(event, sizeof(event), *in.board);
  GolfCardCanvas cv = golf_card_canvas(c);
  golf_table_draw(cv, event, old ? was : now, old && ps.change ? was : now, t);
}

inline void golf_race(GolfCanvas &c, const GolfPageIn &in, const GolfPageState &ps, float t) {
  if (ps.look == GolfPageLook::BROADCAST)
    golf_broadcast(c, in, ps, t);
  else if (golf_fills_screen(c.w, c.h))
    golf_spotlight_big(c, in, ps, t);
  else
    golf_spotlight(c, in, ps, t);
}

// ---- How they got here -----------------------------------------------------

inline void golf_climb(GolfCanvas &c, const GolfPageIn &in, const GolfPageState &ps, float s) {
  const bool wide = c.w >= 128, tall = c.h >= 128, strip = c.w >= 256 && !tall;
  ::golf::ClimbRow rows[::golf::kClimbGolfers]{};
  uint32_t colours[::golf::kClimbGolfers]{};
  const GolfSeen *seen[::golf::kClimbGolfers]{};
  const size_t n = golf_shown(in, ps, seen, ::golf::kClimbGolfers);
  for (size_t i = 0; i < n; i++) {
    const GolfExtra *e = golf_extra(in, seen[i]->id);  // golf_climb_ready found it
    for (int r = 0; r < 3; r++)
      rows[i].after[r] = e->after[r];
    const uint32_t mine = golf_follow_rgb(in, seen[i]->id);
    colours[i] = mine != 0 ? mine : ::golf::kClimbColours[i];
  }
  ::golf::draw_climb(c, rows, n, s, colours);
  for (size_t i = 0; i < n; i++) {
    const float k = ::golf::clamp01((s - 0.4f - (float) i * 0.9f) / 1.4f);
    if (k < 1.0f)
      continue;
    const int y = (int) std::lround(::golf::climb_y((int) i + 1, c.h));
    const GolfRow *r = golf_row_of(*in.board, seen[i]->id);  // golf_shown found it
    char name[16];
    golf_upper(name, sizeof(name), r->last, tall ? 9 : strip ? 12 : wide ? 5 : 3);
    const ::golf::Flag *flag = golf_flag_of(in, seen[i]->id);
    // The words beside "now": a flag and the name, or on the square the
    // name in the bigger font, centred on its line's end, over the places
    const int x = ::golf::climb_cols(c.w)[3] + 6;
    if (wide) {
      if (tall) {
        golf_text(c, x, y - 2, name, colours[i], GolfFont::F12);
      } else {
        ::golf::draw_race_flag(c, strip ? x : 71, y + 1, flag);
        golf_text(c, strip ? x + 10 : 80, y, name, colours[i]);
      }
      // From the golfer's place, which counts ties as the place after round
      // 1 does, not the row it is drawn on
      const int now_place = seen[i]->place != 0 ? (int) seen[i]->place : (int) (i + 1);
      const int up = (int) rows[i].after[0] - now_place;
      char tag[6];
      if (up > 0)
        snprintf(tag, sizeof(tag), "+%d", up);
      else if (up == 0)
        snprintf(tag, sizeof(tag), "=");
      else
        snprintf(tag, sizeof(tag), "%d", up);
      if (tall)
        golf_text(c, x, y + 10, tag, up > 0 ? kGolfUp : kGolfDim);
      else
        golf_text_r(c, c.w, y, tag, up > 0 ? kGolfUp : kGolfDim);
    } else {
      ::golf::draw_race_flag(c, 36, y + 1, flag);
      golf_text(c, 45, y, name, colours[i]);
    }
  }
  if (s < 1.6f || !wide) {
    golf_head_bar(c, wide ? "HOW THEY GOT HERE" : "CLIMB", "");
  } else {
    golf_fill(c, 0, 0, c.w - 1, 7, 0);
    const std::array<int16_t, 4> cols = ::golf::climb_cols(c.w);
    static const char *const kCols[4] = {"R1", "R2", "R3", "NOW"};
    for (int k = 0; k < 4; k++)
      golf_text_c(c, cols[k] + 1, 0, kCols[k], k == 3 ? kGolfGold : kGolfDim);
    golf_text_r(c, c.w, 0, "SINCE R1", kGolfDim);
  }
}

// ---- Movers today ----------------------------------------------------------

// Places moved since the round started: up is positive; 0 when unknown.
inline int golf_moved(const GolfPageIn &in, const GolfSeen &g) {
  const GolfExtra *e = golf_extra(in, g.id);
  if (e == nullptr || g.place == 0)
    return 0;
  int start = e->round_start;
  const int round = in.board != nullptr ? in.board->round : 0;
  if (start == 0 && round >= 2 && round <= 4)
    start = e->after[round - 2];
  return start == 0 ? 0 : start - (int) g.place;
}

inline void golf_movers(GolfCanvas &c, const GolfPageIn &in, const GolfPageState &ps, float s) {
  const bool wide = c.w >= 128;
  const GolfBoard &b = *in.board;
  const GolfSeen *seen[::golf::kMoverRows]{};
  const size_t n = golf_shown(in, ps, seen, ::golf::kMoverRows);
  int8_t moved[::golf::kMoverRows]{};
  for (size_t i = 0; i < n; i++) {
    const int m = golf_moved(in, *seen[i]);
    moved[i] = (int8_t) (m > 99 ? 99 : m < -99 ? -99 : m);
  }
  ::golf::draw_movers(c, moved, n, s);
  const ::golf::MoverLayout ml = ::golf::mover_layout(c.w, c.h);
  for (size_t i = 0; i < n; i++) {
    const int y = ml.top + (int) i % ml.per_col * ml.row_h;
    const float k = ::golf::ease_out((s - (float) i * 0.12f) / 0.5f);
    const int dx = (int) ((1.0f - k) * (float) c.w);
    const GolfSeen &g = *seen[i];
    const GolfRow *r = golf_row_of(b, g.id);  // golf_shown found it
    const uint32_t mine = golf_follow_rgb(in, g.id);
    const uint32_t nc = mine != 0 ? mine : i == 0 ? kGolfGold : kGolfWhite;
    char name[16], tot[8];
    golf_upper(name, sizeof(name), r->last, ml.z > 1 ? (ml.per_col < ::golf::kMoverRows ? 10 : 12) : wide ? 8 : 5);
    golf_par_text(tot, sizeof(tot), g.total);
    const ::golf::Flag *flag = golf_flag_of(in, g.id);
    if (ml.z > 1) {
      // The bigger screens: the arrow, how many places, the name and the
      // total, in the 12 px font, in the row's column
      const int x = (int) i / ml.per_col * ml.col_w + dx, ty = y + (ml.bar_h - 12) / 2;
      const int right = ml.per_col < ::golf::kMoverRows ? x + ml.col_w - 6 : c.w + dx;
      if (moved[i] != 0) {
        char num[4];
        snprintf(num, sizeof(num), "%d", moved[i] > 0 ? moved[i] : -moved[i]);
        golf_text(c, x + 15, ty, num, moved[i] > 0 ? kGolfUp : kGolfRed, GolfFont::F12);
      }
      golf_text(c, x + 28, ty, name, nc, GolfFont::F12);
      golf_text_r(c, right, ty, tot, golf_score_rgb(g.total), GolfFont::F12);
      continue;
    }
    if (wide) {
      char place[8];
      golf_place_text(place, sizeof(place), g.place, g.tied);
      golf_text_r(c, 15 + dx, y, place, kGolfWhite);
      ::golf::draw_race_flag(c, 17 + dx, y + 1, flag);
      golf_text(c, 26 + dx, y, name, nc);
      if (moved[i] != 0) {
        char num[4];
        snprintf(num, sizeof(num), "%d", moved[i] > 0 ? moved[i] : -moved[i]);
        golf_text(c, 77 + dx, y, num, moved[i] > 0 ? kGolfUp : kGolfRed);
      }
      if (g.today[0] != '\0')
        golf_text_r(c, 104 + dx, y, g.today, kGolfDim);
    } else {
      ::golf::draw_race_flag(c, dx, y + 1, flag);
      golf_text(c, 9 + dx, y, name, nc);
    }
    golf_text_r(c, c.w + dx, y, tot, golf_score_rgb(g.total));
  }
  golf_head_bar(c, wide ? "MOVERS TODAY" : "MOVERS", wide && ml.z == 1 ? "TODAY  TOT" : "");

  // The ticker, from the newest read even while the rows are held: the
  // leader's holes, the best round today among the top ten, how many of them
  // are under par. One a turn, each turn the next, so each is read whole: the
  // movers' 7 seconds scroll 154 px, less than the three together.
  char parts[3][48];
  int np = 0;
  const GolfRow *lead = ps.nnow > 0 ? golf_row_of(b, ps.now[0].id) : nullptr;
  if (lead != nullptr && lead->thru > 0 && lead->thru < 18)
    snprintf(parts[np++], sizeof(parts[0]), "LEADER THRU %u", (unsigned) lead->thru);
  const GolfRow *best = nullptr;
  int best_today = 0, top = 0, under = 0;
  for (const GolfRow &row : b.rows) {
    if (row.pos == 0 || row.pos > kGolfTopRows || !golf_drawable(row))
      continue;
    int v = 0;
    top++;
    if (golf_score(row.score, v) && v < 0)
      under++;
    if (golf_score(row.today, v) && (best == nullptr || v < best_today)) {
      best = &row;
      best_today = v;
    }
  }
  if (best != nullptr) {
    char who[12], par[8];
    golf_upper(who, sizeof(who), best->last, 10);
    golf_par_text(par, sizeof(par), best_today);
    snprintf(parts[np++], sizeof(parts[0]), "BEST ROUND IN THE TOP %d %s %s", top, who, par);
  }
  if (top > 0)
    snprintf(parts[np++], sizeof(parts[0]), "%d OF THE TOP %d UNDER PAR", under, top);
  golf_fill(c, 0, c.h - 8, c.w - 1, c.h - 1, 0);
  for (int x = 0; x < c.w; x++)
    c.put(x, c.h - 9, kGolfRule);
  if (np == 0)
    return;
  const char *msg = parts[ps.ticker_turn % np];
  const int tw = golf_text_w(msg);
  if (tw <= c.w) {
    golf_text(c, (c.w - tw) / 2, c.h - 8, msg, kGolfWhite);
  } else {
    // Still for half a second, then to its end: 22 px a second, faster when
    // that would not reach the end (39 letters at 64 wide) by 6.5 s
    const float span = (float) (tw - c.w);
    const float v = span / 6.0f > 22.0f ? span / 6.0f : 22.0f;
    const float off = (s - 0.5f) * v;
    golf_text(c, -(int) (off < 0.0f ? 0.0f : off > span ? span : off), c.h - 8, msg, kGolfWhite);
  }
}

// Before the movers draw: a new turn of them moves the ticker to its next
// part. loop is the board's loop within the scene's turn.
inline void golf_ticker_turn(GolfPageState &ps, uint16_t loop) {
  if (ps.ticker_since == ps.since_ms && ps.ticker_loop == loop)
    return;
  if (ps.ticker_since != 0)
    ps.ticker_turn++;
  ps.ticker_since = ps.since_ms;
  ps.ticker_loop = loop;
}

// ---- Your golfer -----------------------------------------------------------

inline void golf_golfer(GolfCanvas &c, const GolfPageIn &in, float t) {
  const bool wide = c.w >= 128;
  const GolfRow *r = golf_your_golfer(in);
  if (r == nullptr)
    return;
  const GolfExtra *e = golf_extra(in, r->id);
  const ::golf::CardRound *card = in.card != nullptr && in.card_id == r->id && in.card->round != 0 ? in.card : nullptr;
  const uint32_t mine = golf_follow_rgb(in, r->id);
  const uint32_t col = mine != 0 ? mine : kGolfWhite;
  int total = 0;
  golf_score(r->score, total);
  char name[12], tot[8], place[8], today[16] = "", thru[12], on[12] = "";
  golf_upper(name, sizeof(name), r->last, wide ? 9 : 6);
  golf_par_text(tot, sizeof(tot), total);
  golf_place_text(place, sizeof(place), r->place, r->tied, r->gone);
  unsigned round = card != nullptr ? card->round : in.board->round;
  int today_v = 0;
  bool today_known = false;
  if (card != nullptr && card->today_known) {
    today_v = card->today;
    today_known = true;
  } else {
    today_known = golf_score(r->today, today_v);
  }
  // A finished tournament shows its last round played. After a playoff
  // ESPN's round is 5, with no score or holes of its own (the RSM Classic's
  // final, 11/23).
  const bool over = card == nullptr && in.board->state == GolfState::POST;
  for (int k = ::golf::kRounds; over && !today_known && e != nullptr && k >= 1; k--)
    if (e->rounds[k - 1] != ::golf::kNotPlayed) {
      round = (unsigned) k;
      today_v = e->rounds[k - 1];
      today_known = true;
    }
  if (today_known) {
    char par[8];
    golf_par_text(par, sizeof(par), today_v);
    snprintf(today, sizeof(today), "R%u %s", round, par);
  }
  const unsigned holes = card != nullptr ? card->thru : r->thru;
  if (holes >= 18 || over)
    snprintf(thru, sizeof(thru), "F");
  else
    snprintf(thru, sizeof(thru), "THRU %u%s", holes, card != nullptr && ::golf::card_thru_starred(*card) ? "*" : "");
  if (card != nullptr && holes < 18 && card->on_hole != 0 && card->on_par != 0)
    snprintf(on, sizeof(on), "ON %u P%u", (unsigned) card->on_hole, (unsigned) card->on_par);

  const ::golf::CardGeom &g = ::golf::card_geom(c.w, c.h);
  if (g.big && c.h >= 128) {
    // The square: the name over the place and total, twice the size, the
    // flag three times, then the line about the round
    char big[12];
    golf_upper(big, sizeof(big), r->last, 9);
    golf_text(c, 0, 0, big, col, GolfFont::F16);
    ::golf::draw_race_flag(c, c.w - 21, 1, golf_flag_of(in, r->id), 3);
    golf_text(c, 0, 18, place, kGolfWhite, GolfFont::F24);
    golf_text_r(c, c.w, 18, tot, golf_score_rgb(total), GolfFont::F24);
    golf_text(c, 0, g.line2_y, today, golf_score_rgb(today_v));
    golf_text(c, 36, g.line2_y, thru, kGolfDim);
    golf_text_r(c, c.w, g.line2_y, on, kGolfDim);
  } else if (g.big) {
    // The strip: name, flag, place and total along the top in the biggest
    // letters, the round and the hole they're on stacked between
    char big[12];
    golf_upper(big, sizeof(big), r->last, 8);
    golf_text(c, 0, 0, big, col, GolfFont::F24);
    ::golf::draw_race_flag(c, golf_text_w(big, GolfFont::F24) + 6, 5, golf_flag_of(in, r->id), 2);
    golf_text(c, 124, 0, place, kGolfWhite, GolfFont::F24);
    const int rx = golf_strip_round_x(golf_text_w(place, GolfFont::F24));
    golf_text(c, rx, g.line2_y, today, golf_score_rgb(today_v));
    golf_text(c, rx, g.line2_y + 10, on[0] != '\0' ? on : thru, kGolfDim);
    golf_text_r(c, c.w, 0, tot, golf_score_rgb(total), GolfFont::F24);
  } else if (wide) {
    golf_text(c, 0, g.name_y, name, col, GolfFont::F12);
    golf_text_r(c, c.w, g.name_y, tot, golf_score_rgb(total), GolfFont::F12);
    golf_text_r(c, c.w - 26, g.name_y + 2, place, kGolfWhite);
    golf_text(c, 0, g.line2_y, today, golf_score_rgb(today_v));
    golf_text(c, 36, g.line2_y, thru, kGolfDim);
    golf_text_r(c, c.w, g.line2_y, on, kGolfDim);
  } else {
    golf_text(c, 0, g.name_y, name, col);
    golf_text_r(c, c.w, g.name_y, tot, golf_score_rgb(total));
    golf_text(c, 0, g.line2_y, place, kGolfWhite);
    golf_text_r(c, c.w, g.line2_y, thru, kGolfDim);
    golf_text(c, 0, g.today_y, today, golf_score_rgb(today_v));
    golf_text(c, 0, g.on_y, on, kGolfDim);
  }

  ::golf::CardCanvas cc{c.px, c.w, c.h, c.stride};
  if (card != nullptr) {
    if (wide)
      for (int h = 1; h <= ::golf::kHoles; h++) {
        const ::golf::CardRect cell = ::golf::card_cell(c.w, h, c.h);
        char num[4];
        snprintf(num, sizeof(num), "%d", h);
        golf_text_c(c, cell.x + 6, g.number_y[(h - 1) / g.per_row], num, kGolfNumber);
      }
    ::golf::draw_scorecard(cc, *card, t);
    for (int h = 1; in.card_strokes != nullptr && h <= ::golf::kHoles; h++) {
      if (!::golf::card_hole_lit(*card, h, t))
        continue;
      const uint8_t st = in.card_strokes[h - 1];
      char d[2] = {st >= 10 ? '+' : (char) ('0' + st), '\0'};
      int x = 0, y = 0;
      ::golf::card_digit_xy(::golf::card_cell(c.w, h, c.h), x, y, g.big);
      golf_text(c, x, y, d, ::golf::hole_colours(card->cls[h - 1]).text, g.big ? GolfFont::F16 : GolfFont::F8);
    }
    return;
  }
  // No holes: the four rounds, each to par where the read has it, today's
  // from the board.
  ::golf::CardRound none{};
  ::golf::draw_scorecard(cc, none, t);
  for (int k = 1; k <= ::golf::kRounds; k++) {
    const ::golf::CardRect box = ::golf::card_round_box(c.w, k, c.h);
    int v = e != nullptr ? e->rounds[k - 1] : ::golf::kNotPlayed;
    bool known = v != ::golf::kNotPlayed;
    if (!known && (unsigned) k == round && today_known) {
      v = today_v;
      known = true;
    }
    char text[16], par[8] = "";
    if (known)
      golf_par_text(par, sizeof(par), v);
    snprintf(text, sizeof(text), "R%d%s%s", k, known ? " " : "", par);
    const GolfFont f = g.big ? GolfFont::F12 : GolfFont::F8;
    golf_text_c(c, box.x + box.w / 2, box.y + (box.h - (g.big ? 12 : 8)) / 2, text,
                known ? golf_score_rgb(v) : kGolfDim, f);
  }
}

// ---- The course map --------------------------------------------------------

// The hole a golfer is on in the round they're playing: the first hole
// without a score after one with a score, in play order, so a start on the
// 10th tee works without knowing it. 0 before their first hole or once
// they're done for the day. ESPN lists a hole once it's finished, so this is
// the hole they're playing now (or walking to).
inline int golf_on_hole(const ::espn::golf::GolfCompetitor &g) {
  const int r = g.current_round;
  if (r < 1 || r > ::golf::kRounds)
    return 0;
  const auto &s = g.strokes[r - 1];
  int played = 0;
  for (int h = 0; h < ::golf::kHoles; h++)
    played += s[h] != 0;
  if (played == 0 || played >= ::golf::kHoles)
    return 0;
  for (int h = 0; h < ::golf::kHoles; h++)
    if (s[h] == 0 && s[(h + ::golf::kHoles - 1) % ::golf::kHoles] != 0)
      return h + 1;
  return 0;
}

// The course's par for each hole, as ESPN scored the holes of the round
// being played (every golfer's on the board, the first that has it), or 0.
// In a week on one course, a hole nobody has played yet this round takes
// its par from an earlier round.
inline void golf_course_pars(const GolfBoard &b, uint8_t *pars) {
  const bool one_course = b.event_id != 0 && b.course_event == b.event_id && b.courses == 1;
  for (int h = 0; h < ::golf::kHoles; h++) {
    pars[h] = 0;
    for (const GolfRow &r : b.rows) {
      const int round = r.scores.current_round;
      if (round < 1 || round > ::golf::kRounds || (b.round != 0 && round != b.round))
        continue;
      const uint8_t p = ::espn::golf::hole_par(r.scores, round - 1, h);
      if (p != 0) {
        pars[h] = p;
        break;
      }
    }
    for (int k = 1; one_course && pars[h] == 0 && k < (int) b.round && k <= ::golf::kRounds; k++)
      for (const GolfRow &r : b.rows)
        if (pars[h] == 0)
          pars[h] = ::espn::golf::hole_par(r.scores, k - 1, h);
  }
}

// The real course drawn from OpenStreetMap when the event's leaderboard
// named a course golf_holes.h packs (course_id, read once an event), else
// null: the holes are then made from par and yards. So is a week played on
// more than one course, where a golfer's round may be on the other one.
inline const ::golf::PackedCourse *golf_packed_course(const GolfBoard &b) {
  if (b.event_id == 0 || b.course_event != b.event_id || b.courses != 1)
    return nullptr;
  return ::golf::find_course_by_espn_id(b.course_id);
}

// FNV-1a of the event's name, the round and the course, so the map is
// painted again for a new event, a new round, or once the event's course
// read lands.
inline uint32_t golf_map_key(const GolfBoard &b, int w) {
  uint32_t h = 2166136261u;
  for (const char *p = b.event; *p != '\0'; p++)
    h = (h ^ (uint8_t) *p) * 16777619u;
  h = (h ^ b.round) * 16777619u;
  h = (h ^ (golf_packed_course(b) != nullptr ? b.course_id : 0u)) * 16777619u;
  return (h ^ (uint32_t) w) * 16777619u;
}

// Whether the map has anybody to show: a drawn golfer on a hole.
inline bool golf_course_fits(const GolfPageIn &in) {
  if (in.board == nullptr || in.map_bg == nullptr)
    return false;
  for (const GolfRow &r : in.board->rows)
    if (golf_drawable(r) && golf_on_hole(r.scores) != 0)
      return true;
  return false;
}

// Paints the next few holes into map_bg; true once the whole map is there.
// The real map is one call (about 4,000 pixels); made-up tiles go three a
// frame, so no frame paints all 18.
inline bool golf_paint_map(const GolfPageIn &in, GolfPageState &ps, int w, int h) {
  const GolfBoard &b = *in.board;
  const uint32_t key = golf_map_key(b, w);
  if (key != ps.map_key || ps.map_w != w) {
    ps.map_key = key;
    ps.map_w = (int16_t) w;
    ps.map_painted = 0;
    ps.map_guessed = false;
    for (int i = 0; i < w * h; i++)
      in.map_bg[i] = 0;
  }
  if (ps.map_painted > ::golf::kMapHoles && !ps.map_guessed)
    return true;
  ::golf::MapCanvas mc;
  mc.px = in.map_bg;
  mc.w = w;
  mc.h = h;
  const ::golf::PackedCourse *course = golf_packed_course(b);
  if (course != nullptr && w >= 128 && !(w >= 256 && h < 128)) {
    ::golf::paint_course_map(mc, ::golf::course_box(w, h, course->aspect_milli), *course);
    ps.map_painted = ::golf::kMapHoles + 1;
    return true;
  }
  const ::golf::TileLayout l = ::golf::tile_layout(w, h);
  uint8_t pars[::golf::kHoles];
  golf_course_pars(b, pars);
  auto paint = [&](int i) {
    const ::golf::MapPx o = ::golf::tile_origin(l, i);
    const ::golf::PackedHole *ph = course != nullptr ? ::golf::course_hole(*course, i + 1) : nullptr;
    ps.map_pars[i] = pars[i];
    if (ph != nullptr) {
      ::golf::paint_tile_packed(mc, o.x, o.y, l.tile_w - 1, l.tile_h - 1, *course, *ph);
      ps.map_pars[i] = ph->par != 0 ? ph->par : 4;
    } else {
      const ::golf::GenHole g = ::golf::gen_hole((uint8_t) (i + 1), pars[i] != 0 ? pars[i] : 4, 0, key);
      ::golf::paint_tile_gen(mc, o.x, o.y, l.tile_w - 1, l.tile_h - 1, g);
    }
  };
  if (ps.map_painted > ::golf::kMapHoles) {
    // The map is whole: paint again, three a frame, the tiles whose par
    // has been learned since
    int n = 0;
    ps.map_guessed = false;
    for (int i = 0; i < ::golf::kMapHoles; i++) {
      if (ps.map_pars[i] != 0)
        continue;
      if (pars[i] != 0 && n < 3) {
        paint(i);
        n++;
      } else {
        ps.map_guessed = true;
      }
    }
    return true;
  }
  for (int k = 0; k < 3 && ps.map_painted < ::golf::kMapHoles; k++, ps.map_painted++) {
    paint(ps.map_painted);
    ps.map_guessed = ps.map_guessed || ps.map_pars[ps.map_painted] == 0;
  }
  if (ps.map_painted >= ::golf::kMapHoles)
    ps.map_painted = ::golf::kMapHoles + 1;
  return ps.map_painted > ::golf::kMapHoles;
}

// When each drawn golfer moved onto the hole they're on: kept per golfer
// id between frames, so a dot walks up its hole between reads.
inline uint32_t golf_on_hole_since(GolfPageState &ps, uint32_t id, uint8_t hole, uint32_t now) {
  GolfPageState::OnHole *free_slot = nullptr;
  for (auto &o : ps.on_hole) {
    if (o.id == id) {
      if (o.hole != hole) {
        o.hole = hole;
        o.since_ms = now;
      }
      return o.since_ms;
    }
    if (o.id == 0 && free_slot == nullptr)
      free_slot = &o;
  }
  if (free_slot == nullptr)
    free_slot = &ps.on_hole[ps.frame % kGolfRowsMax];
  // First seen on this hole now: say they're a third of the way along
  // rather than all on the tee.
  *free_slot = GolfPageState::OnHole{id, hole, now - 4u * 60000u};
  return free_slot->since_ms;
}

// The name's x on that line: 22, or 3 px past a place of four characters
// (T100 is 24 px from x 1), so a 12-letter name (72 px) still ends before
// a total of three characters right-aligned from x 110.
inline int golf_line12_name_x(int place_w) { return 1 + place_w + 3 > 22 ? 1 + place_w + 3 : 22; }

// One golfer on a line in the 12 px font: place, name, total (the
// square's course map, under the course).
inline void golf_line12(GolfCanvas &c, const GolfPageIn &in, const GolfRow &r, int y) {
  char place[8], name[16], tot[8];
  int total = 0;
  golf_score(r.score, total);
  golf_place_text(place, sizeof(place), r.place, r.tied, r.gone);
  golf_upper(name, sizeof(name), r.last, 12);
  golf_par_text(tot, sizeof(tot), total);
  const uint32_t mine = golf_follow_rgb(in, r.id);
  golf_text(c, 1, y, place, kGolfDim, GolfFont::F12);
  golf_text(c, golf_line12_name_x(golf_text_w(place, GolfFont::F12)), y, name,
            mine != 0 ? mine : r.place == 1 ? kGolfGold : kGolfWhite, GolfFont::F12);
  golf_text_r(c, c.w, y, tot, golf_score_rgb(total), GolfFont::F12);
}

// "1 HOJGAARD -14" in 8 px letters (the strip's course map's top line)
inline int golf_short_line(char *out, size_t n, const GolfRow &r) {
  char place[8], name[12];
  golf_place_text(place, sizeof(place), r.place, r.tied, r.gone);
  golf_upper(name, sizeof(name), r.last, 9);
  return snprintf(out, n, "%s %s %s", place, name, r.score);
}

inline void golf_course(GolfCanvas &c, const GolfPageIn &in, GolfPageState &ps, float t) {
  const bool wide = c.w >= 128, tall = c.h >= 128, strip = c.w >= 256 && !tall;
  const GolfBoard &b = *in.board;
  const bool ready = golf_paint_map(in, ps, c.w, c.h);
  for (int y = 0; y < c.h; y++)
    memcpy(c.px + (size_t) y * (c.stride > 0 ? c.stride : c.w), in.map_bg + (size_t) y * c.w,
           sizeof(uint16_t) * (size_t) c.w);
  const ::golf::PackedCourse *course = golf_packed_course(b);
  const bool real = course != nullptr && wide && !strip;
  if (ready) {
    uint8_t pars[::golf::kHoles];
    golf_course_pars(b, pars);
    ::golf::MapGolfer dots[kGolfRowsMax];
    size_t n = 0;
    for (const GolfRow &r : b.rows) {
      const int hole = golf_on_hole(r.scores);
      if (!golf_drawable(r) || hole == 0 || n >= (size_t) kGolfRowsMax)
        continue;
      const uint32_t since = golf_on_hole_since(ps, r.id, (uint8_t) hole, in.now_ms);
      const uint32_t mine = golf_follow_rgb(in, r.id);
      dots[n++] = ::golf::MapGolfer{(uint8_t) hole,
                                    ::golf::hole_frac_estimate(in.now_ms - since, pars[hole - 1] != 0 ? pars[hole - 1] : 4),
                                    mine, mine != 0, r.place == 1};
    }
    ::golf::MapCanvas mc;
    mc.px = c.px;
    mc.w = c.w;
    mc.h = c.h;
    mc.stride = c.stride;
    if (real)
      ::golf::draw_course_dots(mc, ::golf::course_box(c.w, c.h, course->aspect_milli), *course, dots, n,
                               (uint32_t) (t * 1000.0f));
    else
      ::golf::draw_tile_dots(mc, ::golf::tile_layout(c.w, c.h), dots, n, (uint32_t) (t * 1000.0f));
  }
  // The leader, and your golfer when it's somebody else (else second)
  const GolfRow *lead = ps.nnow > 0 ? golf_row_of(b, ps.now[0].id) : nullptr;
  const GolfRow *you = golf_your_golfer(in);
  if (you == lead)
    you = ps.nnow > 1 ? golf_row_of(b, ps.now[1].id) : nullptr;
  if (real && tall) {
    // The square: the two of them under the course
    golf_fill(c, 0, c.h - ::golf::kMapFooter, c.w - 1, c.h - 1, 0);
    if (lead != nullptr)
      golf_line12(c, in, *lead, c.h - 25);
    if (you != nullptr)
      golf_line12(c, in, *you, c.h - 12);
  } else if (real) {
    // The top five beside the map, in their colours
    const ::golf::MapBox box = ::golf::course_box(c.w, c.h, course->aspect_milli);
    const int x = box.x + box.w + 2;
    golf_fill(c, x - 1, 8, c.w - 1, c.h - 1, 0);
    int y = 10;
    for (uint8_t i = 0; i < ps.nnow && i < 5; i++, y += 10) {
      const GolfRow *r = golf_row_of(b, ps.now[i].id);
      const uint32_t mine = golf_follow_rgb(in, ps.now[i].id);
      char name[8], tot[8];
      golf_upper(name, sizeof(name), r != nullptr ? r->last : "", (size_t) ((c.w - x - 16) / 5));
      golf_par_text(tot, sizeof(tot), ps.now[i].total);
      golf_text(c, x, y, name, mine != 0 ? mine : i == 0 ? kGolfGold : kGolfWhite);
      golf_text_r(c, c.w, y, tot, golf_score_rgb(ps.now[i].total));
    }
  }
  char head[32];
  if (strip) {
    // The holes' numbers over their tiles, the leader's hole in gold and
    // your golfer's in your colour; along the top the event, the leader
    // and your golfer
    const ::golf::TileLayout l = ::golf::tile_layout(c.w, c.h);
    const int ny = ::golf::kMapHeader + 1;
    const int lh = lead != nullptr ? golf_on_hole(lead->scores) : 0;
    const int yh = you != nullptr ? golf_on_hole(you->scores) : 0;
    const uint32_t yc = you != nullptr && golf_follow_rgb(in, you->id) != 0 ? golf_follow_rgb(in, you->id) : kGolfWhite;
    golf_fill(c, 0, ::golf::kMapHeader, c.w - 1, l.y0 - 1, 0);
    for (int h = 1; h <= ::golf::kMapHoles; h++) {
      const ::golf::MapPx o = ::golf::tile_origin(l, h - 1);
      char num[4];
      snprintf(num, sizeof(num), "%d", h);
      const uint32_t box = h == lh ? kGolfGold : h == yh ? yc : 0;
      if (box != 0)
        golf_fill(c, o.x, ny - 1, o.x + l.tile_w - 2, ny + 7, box);
      golf_text_c(c, o.x + l.tile_w / 2, ny, num, box != 0 ? 0x000001 : kGolfDim);
    }
    golf_event_head(head, sizeof(head), b, 14);
    golf_head_bar(c, head, "");
    char line[32];
    if (lead != nullptr) {
      golf_short_line(line, sizeof(line), *lead);
      golf_text(c, 84, 0, line, kGolfGold);
    }
    if (you != nullptr) {
      golf_short_line(line, sizeof(line), *you);
      golf_text_r(c, c.w, 0, line, yc);
    }
  } else if (wide) {
    // The course's first word ("AUGUSTA"), else COURSE
    const char *right = real ? course->name : "COURSE";
    const char *sp = strchr(right, ' ');
    char up[24];
    golf_upper(up, sizeof(up), right, sp != nullptr ? (size_t) (sp - right) : 12);
    golf_event_head(head, sizeof(head), b, (c.w - 1 - golf_text_w(up) - 4) / 5);
    golf_head_bar(c, head, up);
  } else {
    char h[kGolfHead];
    ::espn::golf_header(b, h);
    golf_head_bar(c, h, "");
  }
}

// ---- The hole cam ----------------------------------------------------------

// The hole a golfer finished last in the round they're playing: the one
// before the hole they're on, in play order. Once all 18 have a score it is
// the one before the tee they started on (the 9th from the 10th tee), or
// the 18th when the start tee isn't known. 0 before their first hole.
inline int golf_last_hole(const ::espn::golf::GolfCompetitor &g) {
  const int r = g.current_round;
  if (r < 1 || r > ::espn::golf::kRounds)
    return 0;
  const auto &s = g.strokes[r - 1];
  int played = 0;
  for (int h = 0; h < ::espn::golf::kHoles; h++)
    played += s[h] != 0;
  if (played == 0)
    return 0;
  const int on = golf_on_hole(g);
  if (on == 0) {
    if (played < ::espn::golf::kHoles)
      return 0;
    const int tee = g.start_hole;
    return tee > 1 && tee <= ::espn::golf::kHoles ? tee - 1 : ::espn::golf::kHoles;
  }
  const int last = on == 1 ? ::espn::golf::kHoles : on - 1;
  return s[last - 1] != 0 ? last : 0;
}

// Whose hole the cam replays: the first followed golfer on the board with a
// hole played, else the leader. Only the PGA Tour sends holes.
inline const GolfRow *golf_cam_subject(const GolfPageIn &in) {
  if (in.board == nullptr || in.board->league != League::PGA)
    return nullptr;
  for (uint8_t i = 0; in.follow != nullptr && i < in.nfollow; i++) {
    const GolfRow *r = golf_row_of(*in.board, in.follow[i]);
    if (r != nullptr && golf_drawable(r[0]) && golf_last_hole(r->scores) != 0)
      return r;
  }
  for (const GolfRow &r : in.board->rows)
    if (golf_drawable(r) && r.place == 1 && golf_last_hole(r.scores) != 0)
      return &r;
  return nullptr;
}

// The replay's turn: its timeline, plus about a second and a half to paint
// the hole and two and a half seconds on the result. 20 s before one is made.
inline float golf_cam_turn(const GolfPageState &ps) {
  return ps.cam.tl.duration > 0 ? ps.cam.tl.duration + 4.0f : 20.0f;
}

// "BIRDIE": the hole's result as a word
inline const char *golf_result_word(int strokes, int par) {
  if (strokes == 1)
    return "HOLE IN ONE";
  switch (strokes - par) {
    case -3:
      return "ALBATROSS";
    case -2:
      return "EAGLE";
    case -1:
      return "BIRDIE";
    case 0:
      return "PAR";
    case 1:
      return "BOGEY";
    case 2:
      return "DOUBLE BOGEY";
    default:
      return strokes - par < 0 ? "ALBATROSS" : "TRIPLE+";
  }
}

inline void golf_holecam(GolfCanvas &c, const GolfPageIn &in, GolfPageState &ps) {
  const bool wide = c.w >= 128;
  const GolfRow *r = golf_cam_subject(in);
  if (r == nullptr)
    return;
  const int round = r->scores.current_round;
  const int hole = golf_last_hole(r->scores);
  const int strokes = r->scores.strokes[round - 1][hole - 1];
  int par = ::espn::golf::hole_par(r->scores, round - 1, hole - 1);
  if (par == 0) {
    uint8_t pars[::espn::golf::kHoles];
    golf_course_pars(*in.board, pars);
    par = pars[hole - 1] != 0 ? pars[hole - 1] : 4;
  }
  // A new golfer, hole or course (the event's course read landing): plan
  // the shots to fit the strokes and paint again
  const ::golf::PackedCourse *course = golf_packed_course(*in.board);
  const uint32_t key = (r->id * 2654435761u) ^ (uint32_t) (round << 8 | hole) ^ (uint32_t) c.w << 16 ^
                       (course != nullptr ? in.board->course_id * 40503u : 0u);
  if (key != ps.cam_key) {
    ps.cam_key = key;
    ps.cam_id = r->id;
    ps.cam_step = 0;
    ps.cam_painted = false;
    const ::golf::PackedHole *ph = course != nullptr ? ::golf::course_hole(*course, hole) : nullptr;
    if (ph != nullptr)
      ps.cam = ::golf::cam_scene(*course, *ph, 0, strokes, key, c.w, c.h);
    else
      ps.cam = ::golf::cam_scene(::golf::gen_hole((uint8_t) hole, (uint8_t) par, 0, key), strokes, key, c.w, c.h);
  }
  const ::golf::CamArea &a = ps.cam.area;
  if (ps.cam_painted && (int32_t) (ps.since_ms - ps.cam_t0) > 0)
    ps.cam_t0 = ps.since_ms;  // a new turn on the same hole plays it again
  if (!ps.cam_painted) {
    ::golf::CamCanvas hc{in.cam_hole_bg, a.w, a.h, 0}, gc{in.cam_green_bg, a.w, a.h, 0};
    // Rows a call: as many pixels a call as eight rows of 128
    ps.cam_painted = ::golf::cam_paint_step(hc, gc, ps.cam, ps.cam_step, a.w > 128 ? 4 : 8);
    ps.cam_t0 = in.now_ms;
  }
  const uint32_t mine = golf_follow_rgb(in, r->id);
  const uint32_t shirt = mine != 0 ? mine : 0x3C78DC;
  float t = ps.cam_painted ? (float) (in.now_ms - ps.cam_t0) / 1000.0f : 0.0f;
  if (t > ps.cam.tl.duration)
    t = ps.cam.tl.duration;  // hold the result
  if (ps.cam_painted) {
    ::golf::CamCanvas cc{c.px, c.w, c.h, c.stride};
    ::golf::draw_holecam(cc, ps.cam, in.cam_hole_bg, in.cam_green_bg, t, shirt);
  }
  // The header: the hole, its par and the golfer
  char head[24], name[12];
  if (wide)
    snprintf(head, sizeof(head), "HOLE %d  PAR %d", hole, par);
  else
    snprintf(head, sizeof(head), "%d P%d", hole, par);
  golf_upper(name, sizeof(name), r->last, wide ? 9 : 6);
  golf_head_bar(c, head, name, kGolfGold, mine != 0 ? mine : kGolfWhite);
  // The result once the ball is in: in the band on a wide panel, the footer
  // on one panel (which shows the golfer's score until then)
  const bool done = ps.cam_painted && ::golf::cam_phase(ps.cam.tl, t).kind == ::golf::CamSeg::RESULT;
  if (done) {
    const char *word = golf_result_word(strokes, par);
    const uint32_t rgb = strokes < par ? kGolfRed : strokes > par ? kGolfBlue : kGolfWhite;
    if (wide) {
      golf_text_c(c, c.w / 2, c.h - ::golf::kCamBandH + 3, word, rgb);
    } else {
      golf_fill(c, 0, c.h - 8, c.w - 1, c.h - 1, 0);
      golf_text_c(c, c.w / 2, c.h - 8, strlen(word) * 5 <= (size_t) c.w ? word : (strokes < par ? "UNDER" : "OVER"),
                  rgb);
    }
  } else if (!wide) {
    char tot[8];
    int total = 0;
    golf_score(r->score, total);
    golf_par_text(tot, sizeof(tot), total);
    golf_fill(c, 0, c.h - 8, c.w - 1, c.h - 1, 0);
    golf_text(c, 0, c.h - 8, "TOTAL", kGolfDim);
    golf_text_r(c, c.w, c.h - 8, tot, golf_score_rgb(total));
  }
}

// ---- The moments -----------------------------------------------------------

// Plays the cue at the front of the queue when nothing is playing, and ends
// the one playing after its length. True while a film is up. A cue older
// than kFilmStaleMs is dropped unplayed: the read is already minutes late.
// So is one from a tour other than the board on screen.
inline bool golf_film_direct(GolfPageState &ps, const GolfPageIn &in) {
  const uint32_t now = in.now_ms == 0 ? 1 : in.now_ms;
  if (!in.moments)
    ps.nfilm = 0;
  if (ps.film.film != ::golf::Film::kCount) {
    if ((float) (now - ps.film_ms) / 1000.0f < ps.film.dur)
      return true;
    ps.film = GolfFilmCue{};
    ps.since_ms = now;  // the scene gets its full turn after the film
  }
  while (ps.nfilm > 0) {
    const GolfFilmCue q = ps.film_q[0];
    memmove(&ps.film_q[0], &ps.film_q[1], sizeof(GolfFilmCue) * (size_t) (ps.nfilm - 1));
    ps.nfilm--;
    if (now - q.at_ms > kFilmStaleMs)
      continue;
    if (in.board != nullptr && q.league != in.board->league)
      continue;
    ps.film = q;
    ps.film_ms = now;
    return true;
  }
  return false;
}

// "17 PAR 3 196Y", on one panel "17 P3 196"
// Without the yardage a bare "3 PAR 3" doesn't read as a hole, so the wide
// header names it, like the hole cam's.
inline void golf_film_hole_head(char *out, size_t n, const GolfFilmCue &q, bool wide) {
  if (wide)
    snprintf(out, n, q.yards > 0 ? "%u PAR %u %uY" : "HOLE %u PAR %u", q.hole, q.par, q.yards);
  else
    snprintf(out, n, q.yards > 0 ? "%u P%u %u" : "%u P%u", q.hole, q.par, q.yards);
}

inline const char *golf_ordinal(int n) {
  return (n % 100 >= 11 && n % 100 <= 13) ? "TH" : n % 10 == 1 ? "ST" : n % 10 == 2 ? "ND" : n % 10 == 3 ? "RD" : "TH";
}

// The words for one piece of a film's text, into out; false for none.
inline bool golf_film_word(const GolfFilmCue &q, const ::golf::FilmText &ft, float t, bool wide, char *out,
                           size_t n) {
  using I = ::golf::FilmTextId;
  using ::golf::Film;
  out[0] = '\0';
  const ::golf::FilmTime tm = ::golf::film_time(q.film, t);
  char tot[8] = "";
  if (q.total != ::espn::golf::kNoTotal)
    golf_par_text(tot, sizeof(tot), q.total);
  switch (q.film) {
    case Film::kHoleInOne:
      if (ft.id == I::kHeader)
        golf_film_hole_head(out, n, q, wide);
      else if (ft.id == I::kName)
        golf_upper(out, n, q.name, wide ? 12 : 10);
      else if (ft.id == I::kTitle)
        snprintf(out, n, "%s", tm.phase == ::golf::kAceCupDrop ? "IN!" : wide ? "HOLE IN ONE" : "HOLE");
      else if (ft.id == I::kTitle2)
        snprintf(out, n, "IN ONE");
      else if (ft.id == I::kDetail)
        snprintf(out, n, wide && q.yards > 0 ? "%u%s, %u YARDS" : "%u%s", q.hole, golf_ordinal(q.hole), q.yards);
      break;
    case Film::kNewLeader:
      if (ft.id == I::kHeader)
        snprintf(out, n, "%s", q.ntop > 1 ? (wide ? "TIED AT THE TOP" : "TIED") : "NEW LEADER");
      else if (ft.id == I::kFooter) {
        if (q.ntop > 1)
          snprintf(out, n, "TIED AT %s", tot);
        else if (q.margin > 0 && q.thru > 0 && q.thru < 18 && wide)
          snprintf(out, n, "LEADS BY %d, THRU %u", q.margin, q.thru);
        else if (q.margin > 0)
          snprintf(out, n, "LEADS BY %d", q.margin);
        else
          snprintf(out, n, "LEADS AT %s", tot);
      }
      break;
    case Film::kCutLine:
      if (ft.id == I::kHeader)
        snprintf(out, n, "%s", !wide ? "CUT" : tm.phase < ::golf::kCutSettle ? "PROJECTED CUT" : "CUT LINE");
      else if (ft.id == I::kHeaderRight)
        golf_par_text(out, n, q.cut);
      else if (ft.id == I::kStamp)
        snprintf(out, n, "%s", wide ? "MADE IT" : "IN");
      else if (ft.id == I::kFooter)
        snprintf(out, n, wide ? "%u PLAY THE WEEKEND" : "%u THROUGH", q.made);
      break;
    case Film::kPlayoff:
      if (ft.id == I::kHeader)
        snprintf(out, n, "PLAYOFF");
      else if (ft.id == I::kHeaderRight)
        snprintf(out, n, "%s", tot);
      else if (ft.id == I::kTitle)
        snprintf(out, n, "%s", tm.phase < ::golf::kPlayoffTrophy ? "SUDDEN DEATH" : "WINS");
      else if (ft.id == I::kName)
        golf_upper(out, n, q.top[0], wide ? 12 : 10);
      else if (ft.id == I::kFooter)
        snprintf(out, n, "%s", wide ? "IN A PLAYOFF" : "PLAYOFF");
      break;
    case Film::kEagle:
      if (ft.id == I::kTitle)
        snprintf(out, n, "%s", q.par > 0 && q.strokes + 3 <= q.par ? (wide ? "ALBATROSS" : "ALBA") : "EAGLE");
      else if (ft.id == I::kName)
        golf_upper(out, n, q.name, 9);
      else if (ft.id == I::kScore) {
        // The total before the eagle, ticking down to the one after. None
        // for a golfer out of the standings (still finishing an earlier round)
        if (q.total == ::espn::golf::kNoTotal)
          break;
        const int off = ::golf::eagle_tick(t).strokes_off;
        const int gain = q.par > q.strokes ? q.par - q.strokes : 2;
        golf_par_text(out, n, q.total + gain - (off >= 2 ? gain : off));
      } else if (ft.id == I::kPlace) {
        if (::golf::eagle_tick(t).new_place ? q.place > 0 : q.place_before > 0)
          golf_place_text(out, n, ::golf::eagle_tick(t).new_place ? q.place : q.place_before,
                          ::golf::eagle_tick(t).new_place ? q.tied : q.tied_before);
      }
      break;
    case Film::kBackNine:
      if (ft.id == I::kKicker)
        snprintf(out, n, "SUNDAY");
      else if (ft.id == I::kTitle)
        snprintf(out, n, "%s", wide ? "BACK NINE" : "BACK");
      else if (ft.id == I::kTitle2)
        snprintf(out, n, "NINE");
      else if (ft.id == I::kDetail)
        golf_upper(out, n, q.event, 20);
      else if (ft.id == I::kHeader)
        snprintf(out, n, "BACK NINE");
      else if (ft.id == I::kHeaderRight)
        snprintf(out, n, "R%u", q.round);
      break;
    case Film::kBirdiePutt:
      if (ft.id == I::kHeader)
        golf_film_hole_head(out, n, q, wide);
      else if (ft.id == I::kName)
        golf_upper(out, n, q.name, wide ? 12 : 10);
      else if (ft.id == I::kTitle)
        snprintf(out, n, "BIRDIE");
      else if (ft.id == I::kScore)
        snprintf(out, n, "%s", tot);
      break;
    default:
      break;
  }
  return out[0] != '\0';
}

// One piece of a film's text as golf_films.h places it, in the page's
// fonts (the mockup's 16 px is the 12 px font, two rows lower).
inline void golf_film_text(GolfCanvas &c, const ::golf::FilmText &ft, const char *s, uint32_t golfer, float t) {
  const GolfFont f = ft.font == ::golf::FilmFont::k8 ? GolfFont::F8 : GolfFont::F12;
  const int fh = f == GolfFont::F8 ? 8 : 12;
  const size_t len = strlen(s);
  const size_t shown = ft.letters == ::golf::kAllLetters || ft.letters > len ? len : ft.letters;
  const int w = (int) len * golf_cell_w(f);
  int x = ft.x;
  if (ft.align == ::golf::FilmAlign::kCentre)
    x -= w / 2;
  else if (ft.align == ::golf::FilmAlign::kRight)
    x -= w;
  const int y = ft.y + (ft.font == ::golf::FilmFont::k16 ? 2 : 0);
  if (ft.box) {
    golf_fill(c, x - 2, y - 1, x + w, y + fh, 0);
    if (ft.outline != 0) {
      ::golf::draw_race_line(c, x - 2, y - 1, x + w, y - 1, ft.outline);
      ::golf::draw_race_line(c, x - 2, y + fh, x + w, y + fh, ft.outline);
      ::golf::draw_race_line(c, x - 2, y - 1, x - 2, y + fh, ft.outline);
      ::golf::draw_race_line(c, x + w, y - 1, x + w, y + fh, ft.outline);
    }
  }
  const uint32_t rgb = ft.rgb == ::golf::kTextGolfer ? golfer : ft.rgb;
  for (size_t i = 0; i < shown; i++)
    golf_glyph(c, x + (int) i * golf_cell_w(f), y, s[i],
               ft.shimmer && ::golf::shimmer_glint((int) i, t) ? 0xFFFFFF : rgb, f);
}

// A row of a board film: place, name and total from x 1 to the right edge
// (in the 12 px letters on a 128 x 128 screen)
inline void golf_film_row(GolfCanvas &c, int x, int y, const char *place, const char *name, int total, uint32_t rgb,
                          bool wide) {
  const GolfFont f = ::golf::film_tall(c.h) ? GolfFont::F12 : GolfFont::F8;
  char nm[16], tot[8];
  golf_par_text(tot, sizeof(tot), total);
  // The name stops a space short of the total
  const int room = (c.w - 1 - golf_text_w(tot, f) - 3 - x) / golf_cell_w(f);
  const int most = wide ? 12 : 6;
  golf_upper(nm, sizeof(nm), name, (size_t) (room < 1 ? 1 : room < most ? room : most));
  golf_text_r(c, x - 2, y, place, kGolfDim, f);
  golf_text(c, x, y, nm, rgb, f);
  golf_text_r(c, c.w - 1, y, tot, golf_score_rgb(total), f);
}

// A cut line row: the surname from the left edge, the total on the right,
// dim with the name when the golfer is under the line.
inline void golf_cut_row(GolfCanvas &c, int y, const char *name, int total, uint32_t rgb, bool in, bool wide) {
  const GolfFont f = ::golf::film_tall(c.h) ? GolfFont::F12 : GolfFont::F8;
  char nm[16], tot[8];
  golf_par_text(tot, sizeof(tot), total);
  const int room = (c.w - 1 - golf_text_w(tot, f) - 3 - 1) / golf_cell_w(f);
  const int most = wide ? 12 : 6;
  golf_upper(nm, sizeof(nm), name, (size_t) (room < 1 ? 1 : room < most ? room : most));
  golf_text(c, 1, y, nm, rgb, f);
  golf_text_r(c, c.w - 1, y, tot, in ? golf_score_rgb(total) : kGolfDim, f);
}

// One frame of the film playing, t seconds in.
inline void golf_film(GolfCanvas &c, const GolfPageIn &in, const GolfPageState &ps, float t) {
  using ::golf::Film;
  const GolfFilmCue &q = ps.film;
  const int w = c.w, h = c.h;
  const bool wide = w >= 128;
  uint32_t shirt = golf_follow_rgb(in, q.id);
  if (shirt == 0)
    shirt = kGolfWhite;
  switch (q.film) {
    case Film::kHoleInOne:
      ::golf::draw_hole_in_one(c, t, shirt);
      break;
    case Film::kNewLeader: {
      // The board before: the top three of the read before, the new leader
      // climbing from where they were (from the third row when lower).
      uint32_t ids[::golf::kLeaderRows]{};
      int16_t totals[::golf::kLeaderRows]{};
      bool gone[::golf::kLeaderRows]{};  // no golfer for the row in this read
      int j = -1, n = 0;
      for (uint8_t i = 0; i < ps.nbefore && n < ::golf::kLeaderRows; i++, n++) {
        ids[n] = ps.before[i].id;
        totals[n] = ps.before[i].total;
        if (ids[n] == q.id)
          j = n;
      }
      if (j < 0) {
        j = n < ::golf::kLeaderRows ? n : ::golf::kLeaderRows - 1;
        n = j + 1;
        ids[j] = q.id;
      }
      totals[j] = q.total;
      // Once the leader has climbed, the rows under the crown are this
      // read's: the golfers after the leader, in its order, with its totals.
      // The read before can have the old leader on a better score.
      if (::golf::film_time(Film::kNewLeader, t).phase >= ::golf::kLeaderCrown) {
        uint8_t k = 0;
        for (int i = 0; i < n; i++) {
          if (i == j)
            continue;
          while (k < ps.nnow && ps.now[k].id == q.id)
            k++;
          gone[i] = k >= ps.nnow;
          if (!gone[i]) {
            ids[i] = ps.now[k].id;
            totals[i] = ps.now[k].total;
          }
          k++;
        }
      }
      ::golf::draw_new_leader(c, t, j);
      for (int i = 0; i < n; i++) {
        const ::golf::LeaderRow r = ::golf::leader_row(i, j, w, t, h);
        if (!r.visible || r.y < 9 || gone[i])
          continue;
        const bool tall = ::golf::film_tall(h);
        const GolfRow *row = in.board != nullptr ? golf_row_of(*in.board, ids[i]) : nullptr;
        const char *nm = i == j ? q.name : row != nullptr ? (wide ? row->name : row->last) : "";
        char place[4];
        snprintf(place, sizeof(place), "%d",
                 tall ? (r.y - ::golf::kTallRowY) / ::golf::kTallRowH + 1 : (int) (r.y - 10) / (wide ? 12 : 10) + 1);
        const int x = i == j ? ::golf::leader_name_x(w, t, h) : (tall ? 22 : wide ? 20 : 13);
        golf_film_row(c, x, r.y, i == j ? "" : place, nm, totals[i], i == j ? kGolfGold : kGolfWhite, wide);
      }
      break;
    }
    case Film::kCutLine: {
      ::golf::draw_cut_line(c, t);
      // The rows slide up from under the bottom edge. Above the line is
      // white, the golfer on the number gold; below it dim.
      for (int i = 0; i < ::espn::golf::kCutRows; i++) {
        if (q.cut_name[i][0] == '\0')
          continue;
        const int y = ::golf::cut_row_y(i, t, h);
        const bool in = ::golf::cut_row_in(i, t);
        const uint32_t rgb = !in ? kGolfDim : i == ::golf::kCutLineSlot - 1 ? kGolfGold : kGolfWhite;
        golf_cut_row(c, y, q.cut_name[i], q.cut_total[i], rgb, in, wide);
      }
      break;
    }
    case Film::kPlayoff: {
      uint32_t shirts[::golf::kPlayoffMax]{};
      const int n = q.ntop < ::golf::kPlayoffMax ? q.ntop : ::golf::kPlayoffMax;
      for (int i = 0; i < n; i++) {
        shirts[i] = golf_follow_rgb(in, q.top_id[i]);
        if (shirts[i] == 0)
          shirts[i] = kGolferColours[(i + 1) % 5];
      }
      shirt = shirts[0];
      ::golf::draw_playoff(c, t, shirts, n);
      if (::golf::film_time(Film::kPlayoff, t).phase < ::golf::kPlayoffTrophy) {
        const int who = wide ? -1 : ::golf::playoff_on_tee(n, w, t);
        for (int i = 0; i < n; i++) {
          if (!wide && i != who)
            continue;
          ::golf::FilmText spot = ::golf::playoff_name_spot(i, n, w, h);
          if (!wide)
            spot.x = (int16_t) (w / 2);
          char nm[13];  // 12 letters fill 64 wide
          golf_upper(nm, sizeof(nm), q.top[i], wide ? 128 / n / 5 : 12);
          golf_film_text(c, spot, nm, shirts[i], t);
        }
      }
      break;
    }
    case Film::kEagle: {
      // The hole cam's green, as the eagle's backdrop
      ::golf::film_clear(c, ::golf::kFilmRough);
      const int cx = (int) (w * 0.62f), cy = h - (wide ? 22 : 18);
      ::golf::draw_race_rect(c, 0, cy - 10, w - 1, h - 1, ::golf::kFilmFairway);
      ::golf::film_ellipse(c, (float) cx, (float) cy, wide ? 22.0f : 13.0f, wide ? 8.0f : 6.0f, ::golf::kFilmGreen);
      c.put(cx, cy, 0);
      c.put(cx + 1, cy, 0);
      ::golf::draw_eagle(c, t, cx, cy);
      break;
    }
    case Film::kBackNine: {
      int gaps[4]{};
      uint32_t colours[4]{};
      int n = 0;
      for (uint8_t i = 0; i < ps.nnow && n < 4; i++, n++) {
        gaps[n] = ps.now[i].total - ps.now[0].total;
        colours[n] = golf_follow_rgb(in, ps.now[i].id);
        if (colours[n] == 0)
          colours[n] = kGolfWhite;
      }
      const ::golf::FilmTime tm = ::golf::film_time(Film::kBackNine, t);
      if (tm.phase == ::golf::kNineFlight) {
        if (in.map_bg != nullptr && ps.map_painted > ::golf::kMapHoles) {
          for (int y = 0; y < h; y++)
            for (int x = 0; x < w && x < ps.map_w; x++)
              c.px[(size_t) y * (c.stride > 0 ? c.stride : c.w) + x] = in.map_bg[(size_t) y * ps.map_w + x];
        } else {
          // No map painted yet: a fairway running away under the header
          ::golf::film_clear(c, ::golf::kFilmRough);
          for (int y = 8; y < h; y++) {
            const int half = 4 + (y - 8) * (wide ? 40 : 20) / (h - 8);
            ::golf::draw_race_line(c, w / 2 - half, y, w / 2 + half, y,
                                   ((y + (int) (t * 12.0f)) / 4) % 2 ? ::golf::kFilmFairway : ::golf::kFilmTee);
          }
        }
      }
      ::golf::draw_back_nine(c, t, gaps, colours, n);
      if (tm.phase == ::golf::kNineRace)
        for (int i = 0; i < n; i++) {
          const GolfRow *row = in.board != nullptr ? golf_row_of(*in.board, ps.now[i].id) : nullptr;
          char place[6];
          golf_place_text(place, sizeof(place), ps.now[i].place, ps.now[i].tied);
          golf_film_row(c, ::golf::film_tall(h) ? 22 : wide ? 16 : 13, ::golf::nine_row_y(i, h), place,
                        row != nullptr ? (wide ? row->name : row->last) : "", ps.now[i].total, colours[i], wide);
        }
      break;
    }
    case Film::kBirdiePutt:
      ::golf::draw_birdie_putt(c, t, shirt);
      break;
    default:
      return;
  }
  const ::golf::FilmTexts texts = ::golf::film_texts(q.film, t, w, h);
  char word[24];
  for (size_t i = 0; i < texts.n; i++)
    if (golf_film_word(q, texts.at[i], t, wide, word, sizeof(word)))
      golf_film_text(c, texts.at[i], word, shirt, t);
}

// The side column on three panels in a row: the top of the board, one
// golfer a line in the 8 px letters (place, surname, total), beside the
// 128 x 64 scene the way the game page lists other scores. A followed golfer
// past the lines shown takes the last line. Column x 0 is a dim rule.
inline void golf_column(GolfCanvas &c, const GolfPageIn &in) {
  golf_fill(c, 0, 0, 0, c.h - 1, kGolfRule);
  if (in.board == nullptr)
    return;
  const GolfRow *show[kGolfColumnRows];
  int n = 0;
  for (const GolfRow &r : in.board->rows)
    if (n < kGolfColumnRows && golf_drawable(r))
      show[n++] = &r;
  const GolfRow *you = golf_your_golfer(in);
  if (you != nullptr && golf_drawable(*you) && n == kGolfColumnRows) {
    bool listed = false;
    for (int i = 0; i < n; i++)
      listed = listed || show[i] == you;
    if (!listed)
      show[n - 1] = you;
  }
  for (int i = 0; i < n; i++) {
    const GolfRow &r = *show[i];
    const int y = i * 9;
    char place[8], name[16], tot[8];
    int total = 0;
    golf_score(r.score, total);
    golf_place_text(place, sizeof(place), r.place, r.tied, r.gone);
    golf_par_text(tot, sizeof(tot), total);
    // The name stops a space short of the total
    const int x = 20, room = (c.w - golf_text_w(tot) - 3 - x) / golf_cell_w(GolfFont::F8);
    golf_upper(name, sizeof(name), r.last, (size_t) (room < 1 ? 1 : room));
    const uint32_t mine = golf_follow_rgb(in, r.id);
    golf_text_r(c, x - 3, y, place, kGolfDim);  // T10 from x 2, a pixel clear of the rule
    golf_text(c, x, y, name, mine != 0 ? mine : r.place == 1 ? kGolfGold : kGolfWhite);
    golf_text_r(c, c.w, y, tot, golf_score_rgb(total));
  }
}

}  // namespace detail

// A message: the title over the line under it. On one panel or 128 x 64,
// the title in the 12 px font when it fits on a line, else the 8 px one on
// up to two, from near the top. On a bigger screen one size up each, the
// pair in the middle of the screen.
inline void golf_message(GolfCanvas &c, const char *title, const char *sub) {
  const bool wide = c.w >= 128, big = c.w >= 256 || c.h >= 128;
  if (!big) {
    const GolfFont tf = golf_text_w(title, GolfFont::F12) <= c.w ? GolfFont::F12 : GolfFont::F8;
    const int y = golf_wrap(c, wide ? 14 : 10, title, tf, kGolfWhite, 2);
    golf_wrap(c, y + 6, sub, GolfFont::F8, kGolfDim, 2);
    return;
  }
  const GolfFont tf = golf_text_w(title, GolfFont::F16) <= c.w ? GolfFont::F16 : GolfFont::F12;
  // How tall the pair is, drawn nowhere first
  GolfCanvas none = c;
  none.px = nullptr;
  const int h = golf_wrap(none, 0, sub, GolfFont::F12, kGolfDim, 2) + 6 + golf_wrap(none, 0, title, tf, kGolfWhite, 2);
  const int y = golf_wrap(c, (c.h - h) / 2, title, tf, kGolfWhite, 2);
  golf_wrap(c, y + 6, sub, GolfFont::F12, kGolfDim, 2);
}

// Draws one frame: clears the canvas, lets Director pick the scene, and
// draws it, or the message. The page calls this several times a second.
inline GolfScene golf_draw(GolfCanvas &c, const GolfPageIn &in, GolfPageState &ps) {
  // Three panels in a row: the scene at 128 x 64 on the left, the leaders
  // beside it. A message keeps the whole width.
  if (golf_side_column(c.w, c.h) && in.board != nullptr && in.msg_title[0] == '\0') {
    const int stride = c.stride > 0 ? c.stride : c.w;
    GolfCanvas left = c, col = c;
    left.w = 128;
    left.stride = col.stride = stride;
    col.px = c.px != nullptr ? c.px + 128 : nullptr;
    col.w = c.w - 128;
    if (col.px != nullptr)
      for (int y = 0; y < col.h; y++)
        memset(col.px + (size_t) y * stride, 0, sizeof(uint16_t) * (size_t) col.w);
    const GolfScene s = golf_draw(left, in, ps);
    detail::golf_column(col, in);
    return s;
  }
  if (c.px != nullptr)
    for (int y = 0; y < c.h; y++)
      memset(c.px + (size_t) y * (c.stride > 0 ? c.stride : c.w), 0, sizeof(uint16_t) * (size_t) c.w);
  ps.frame++;
  if (in.board != nullptr)
    detail::golf_take_read(ps, *in.board);
  if (in.msg_title[0] != '\0' || in.board == nullptr) {
    ps.scene = GolfScene::COUNT;
    golf_message(c, in.msg_title, in.msg_sub);
    return GolfScene::COUNT;
  }
  // A new look is on screen at once: the leaderboard starts its turn, with no
  // change left to play in a look it didn't open in.
  const GolfPageLook look = golf_look_now(in.look, c.w, c.h);
  if (look != ps.look) {
    if (ps.look != GolfPageLook::AUTO) {
      ps.change = ps.playing = ps.held = false;
      if (detail::golf_scene_fits(in, ps, GolfScene::BOARD) && (in.scenes & (1u << (uint8_t) GolfScene::BOARD))) {
        ps.scene = GolfScene::BOARD;
        ps.since_ms = in.now_ms == 0 ? 1 : in.now_ms;
      }
    }
    ps.look = look;
  }
  const ::golf::Film film = ps.film.film;
  const bool board = ps.scene == GolfScene::BOARD;
  // The board's next turn has the new rows on when a film has told the change:
  // any film over the board, and a new leader's or a playoff's over any scene.
  // The old leader must not follow the film that crowned the new one.
  bool told = film == ::golf::Film::kNewLeader || film == ::golf::Film::kPlayoff ||
              (board && film != ::golf::Film::kCount);
  // The board keeps the read before up, and so do its parts after the race.
  // When its leader is out of this one there is no strip to keep: the new rows
  // go on at once, and there is no change left to play. The big screens' table
  // holds its own rows, and the parts after it have the newest read.
  ps.held = ps.change && board && (look == GolfPageLook::SPOTLIGHT || !golf_fills_screen(c.w, c.h));
  if (ps.held && !detail::golf_still_in(ps, ps.before[ps.order_before[0]].id))
    told = true;
  if (told)
    ps.change = ps.playing = ps.held = false;
  if (detail::golf_film_direct(ps, in)) {
    detail::golf_film(c, in, ps, (float) ((in.now_ms == 0 ? 1 : in.now_ms) - ps.film_ms) / 1000.0f);
    return ps.scene;
  }
  detail::golf_direct(ps, in);
  const float t = (float) ((in.now_ms == 0 ? 1 : in.now_ms) - ps.since_ms) / 1000.0f;
  switch (ps.scene) {
    case GolfScene::BOARD: {
      if (detail::golf_climb_ready(in, ps)) {
        const ::golf::PartTime p = ::golf::board_part(t);
        if (p.part == ::golf::BoardPart::kRace)
          detail::golf_race(c, in, ps, p.t);
        else if (p.part == ::golf::BoardPart::kClimb)
          detail::golf_climb(c, in, ps, p.t);
        else {
          detail::golf_ticker_turn(ps, (uint16_t) (t > 0.0f ? t / ::golf::kBoardLoop : 0.0f));
          detail::golf_movers(c, in, ps, p.t);
        }
      } else if (t < ::golf::kRaceEnd) {
        detail::golf_race(c, in, ps, t);
      } else {
        detail::golf_ticker_turn(ps, 0);
        detail::golf_movers(c, in, ps, t - ::golf::kRaceEnd);
      }
      break;
    }
    case GolfScene::GOLFER:
      detail::golf_golfer(c, in, t);
      break;
    case GolfScene::COURSE:
      detail::golf_course(c, in, ps, t);
      break;
    case GolfScene::HOLECAM:
      detail::golf_holecam(c, in, ps);
      break;
    default:
      golf_message(c, "GOLF", "No scores yet");
      break;
  }
  return ps.scene;
}

// Your golfer's par for each hole of round `round` (1 to 4): for a played
// hole, its strokes less ESPN's to-par for it, which is right on whichever
// course the round was played. A hole still to play, or one ESPN scored only
// as "OTHER" (4 or more over), takes the field's par for it, but only in a
// week played on one course: on two, the field's par may be the other
// course's, so the hole stays 0 and a round with such a hole stays plain.
inline ::golf::CoursePars golf_card_pars(const GolfBoard &b, const ::espn::golf::GolfCompetitor &g, int round) {
  ::golf::CoursePars pars{};
  if (round < 1 || round > ::golf::kRounds)
    return pars;
  bool missing = false;
  for (int h = 0; h < ::golf::kHoles; h++) {
    pars[h] = ::espn::golf::hole_par(g, round - 1, h);
    missing = missing || pars[h] == 0;
  }
  const bool one_course = b.event_id != 0 && b.course_event == b.event_id && b.courses == 1;
  if (!missing || !one_course)
    return pars;
  uint8_t field[::golf::kHoles];
  detail::golf_course_pars(b, field);
  for (int h = 0; h < ::golf::kHoles; h++)
    if (pars[h] == 0)
      pars[h] = field[h];
  return pars;
}

// What the read has past each row (golf.h GolfRow::scores and after) into
// `in`: each row's country, rounds and places after each round into
// `extra` (kGolfRowsMax of them), and your golfer's round hole by hole into
// `card`. Call with in.board and in.follow set. The card's cells take their
// colours from golf_card_pars().
inline void golf_page_feed(GolfPageIn &in, GolfExtra *extra, ::golf::CardRound &card) {
  in.extra = extra;
  in.nextra = 0;
  in.card = nullptr;
  in.card_strokes = nullptr;
  in.card_id = 0;
  if (in.board == nullptr)
    return;
  for (const GolfRow &r : in.board->rows) {
    if (in.nextra >= kGolfRowsMax)
      break;
    GolfExtra &e = extra[in.nextra++];
    e = GolfExtra{};
    e.id = r.id;
    memcpy(e.country, r.scores.country.data(), sizeof(e.country) - 1);
    e.country[sizeof(e.country) - 1] = '\0';
    memcpy(e.after, r.after, sizeof(e.after));
    for (int k = 0; k < 4; k++)
      e.rounds[k] = r.scores.round_to_par[k];
  }
  const GolfRow *you = detail::golf_your_golfer(in);
  if (you == nullptr || you->scores.current_round == 0)
    return;
  card = ::golf::card_round(you->scores, golf_card_pars(*in.board, you->scores, you->scores.current_round));
  if (card.round == 0 || card.thru == 0)
    return;
  in.card = &card;
  in.card_strokes = you->scores.strokes[card.round - 1].data();
  in.card_id = you->id;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
