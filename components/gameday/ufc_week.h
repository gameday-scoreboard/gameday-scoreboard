// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page before a card starts: the fight week countdown and, on fight
// day, the tale of the tape. Both are about the bout ufc_pick gives, and the
// bout board (ufc_page.h) takes over once a bout on the card is under way.
//
// Countdown: the event, the two fighters, the weight class, and when their
// part of the card starts, in the panel's time zone. ESPN times a bout by its
// card part (main card, prelims), so that start is all a countdown can
// promise: on 12/5/2026 the main card was listed for 12:00 PM Central and
// its main event began at 3:03 PM.
//
// Tale of the tape: record, height, reach and age. The record is on the card;
// the rest is each fighter's own document on ESPN's core API (about 950 bytes
// gzipped), read once per fighter on fight day. All 26 fighters of UFC 335
// had height, reach and age there three days before it.
//
// Pure, with no ESPHome includes, so the host tests compile it.
#pragma once

#include <ctime>

#include "ufc_page.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// A card that starts this soon counts as fight day even past midnight
constexpr int64_t kUfcSoonS = 12 * 60 * 60;
// On fight day the countdown and the tape take turns, this long each
constexpr int64_t kUfcSceneS = 10;

// ---- The tape read ---------------------------------------------------------

struct UfcTape {
  uint32_t id{0};     // ESPN's athlete id, 0 for none read
  uint16_t reach{0};  // tenths of an inch (72.5" is 725), 0 when ESPN has none
  uint8_t height{0};  // inches, 0 for none
  uint8_t age{0};     // years, 0 for none
};

// A fighter's document on the core API. In espn_parse.cpp.
void ufc_fighter_url(char *out, size_t n, uint32_t fighter);

// False for another fighter's document or none. A value outside any
// fighter's range counts as missing.
template<typename TInput> bool parse_ufc_tape(TInput &input, uint32_t fighter, UfcTape &out) {
  JsonDocument filter(detail::json_allocator());
  filter["id"] = true;
  filter["height"] = true;
  filter["reach"] = true;
  filter["age"] = true;
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || fighter == 0 || detail::ufc_id(doc["id"]) != fighter)
    return false;
  UfcTape t;
  t.id = fighter;
  const float height = doc["height"] | 0.0f, reach = doc["reach"] | 0.0f;
  const int age = doc["age"] | 0;
  if (height >= 48 && height <= 96)
    t.height = (uint8_t) (height + 0.5f);
  if (reach >= 48 && reach <= 99)
    t.reach = (uint16_t) (reach * 10 + 0.5f);
  if (age >= 16 && age <= 99)
    t.age = (uint8_t) age;
  out = t;
  return true;
}

bool parse_ufc_tape_from(WxSource &input, uint32_t fighter, UfcTape &out);

// ---- When ------------------------------------------------------------------

// Before the card, with the bout's start still to come: the countdown's time.
// Never while the clock isn't set (now 0).
inline bool ufc_before(const UfcCard &c, int bout, int64_t now) {
  return now != 0 && bout >= 0 && bout < c.n && c.bout[bout].state == UfcState::SCHEDULED && c.bout[bout].start > now &&
         !ufc_underway(c);
}

// The last read ran with no clock (a power cut) and it is set now: read again,
// since that one couldn't tell it was fight day and skipped the tapes, and the
// next could be half an hour off.
inline bool ufc_clock_came(bool no_clock, int64_t now) { return no_clock && now != 0; }

// Local calendar days from now to `at`: 0 today, 1 tomorrow
inline int ufc_days(int64_t at, int64_t now) {
  auto day = [](int64_t t) {
    const time_t tt = (time_t) t;
    struct tm lt {};
    localtime_r(&tt, &lt);
    return wx_days_from_civil(lt.tm_year + 1900, (unsigned) lt.tm_mon + 1, (unsigned) lt.tm_mday);
  };
  return (int) (day(at) - day(now));
}

inline bool ufc_fight_day(int64_t at, int64_t now) { return at - now < kUfcSoonS || ufc_days(at, now) == 0; }

// "SAT 8:00 PM"; six days out or more, "SAT DEC 12"
inline void ufc_when_text(char *out, size_t n, int64_t at, int64_t now) {
  const time_t tt = (time_t) at;
  struct tm lt {};
  localtime_r(&tt, &lt);
  char raw[24];
  strftime(raw, sizeof(raw), at - now < 6 * 86400 ? "%a %l:%M %p" : "%a %b %e", &lt);
  // Upper case, without the space %l and %e pad with
  detail::ufc_upper(out, n, raw);
}

// "9 DAYS", "TOMORROW", and on fight day "5H 12M" or "42 MIN"
inline void ufc_left_text(char *out, size_t n, int64_t at, int64_t now) {
  if (ufc_fight_day(at, now)) {
    const int mins = at > now ? (int) ((at - now + 59) / 60) : 0;
    if (mins >= 60)
      snprintf(out, n, "%dH %02dM", mins / 60, mins % 60);
    else
      snprintf(out, n, "%d MIN", mins);
    return;
  }
  const int days = ufc_days(at, now);
  if (days == 1)
    snprintf(out, n, "TOMORROW");
  else
    snprintf(out, n, "%d DAYS", days);
}

// The event without its fighters: "UFC 335", "UFC FIGHT NIGHT". Over `max`
// letters it loses the UFC in front, then its end.
inline void ufc_event_text(char *out, size_t n, const char *name, size_t max) {
  const char *colon = strchr(name, ':');
  size_t k = colon != nullptr ? (size_t) (colon - name) : strlen(name);
  if (k > max && strncmp(name, "UFC ", 4) == 0) {
    name += 4;
    k -= 4;
  }
  if (k > max)
    k = max;
  if (k + 1 > n)
    k = n - 1;
  memcpy(out, name, k);
  out[k] = '\0';
}

// ---- The scenes ------------------------------------------------------------

struct UfcWeekIn {
  const UfcCard *card{nullptr};
  int bout{-1};                      // the bout it is about, one ufc_before is true for
  const UfcBoutInfo *info{nullptr};  // its document, when read
  const UfcTape *red{nullptr};       // the fighters' tapes, when both are read
  const UfcTape *blue{nullptr};
  int64_t now{0};
  // On a bigger screen: the fighters' pictures at the bout board's size, and
  // whether they are faces (else flags, ESPN having no face of one of them)
  UfcPic pic[2]{};
  bool faces{true};
};

// The tape's turn: fight day, both fighters read, and every other kUfcSceneS
inline bool ufc_tape_turn(const UfcWeekIn &in) {
  return in.red != nullptr && in.blue != nullptr && ufc_fight_day(in.card->bout[in.bout].start, in.now) &&
         in.now / kUfcSceneS % 2 == 1;
}

namespace detail {

// "RED VS BLUE" on one line of the two-panel countdown, in the bigger font
// when it fits, across the middle of the canvas
inline void ufc_versus(UfcCanvas &c, int y, const UfcBout &b) {
  char red[16], blue[16];
  ufc_fit(red, sizeof(red), ufc_name_or_tba(b.red), 13);
  ufc_fit(blue, sizeof(blue), ufc_name_or_tba(b.blue), 13);
  if (strlen(red) + strlen(blue) + 4 > 25) {
    ufc_fit(red, sizeof(red), ufc_name_or_tba(b.red), 10);
    ufc_fit(blue, sizeof(blue), ufc_name_or_tba(b.blue), 10);
  }
  const int letters = (int) (strlen(red) + strlen(blue)) + 4;
  const UfcFont f = letters * ufc_cell_w(UfcFont::F12) <= c.w ? UfcFont::F12 : UfcFont::F8;
  if (f == UfcFont::F8)
    y += 2;
  int x = c.w / 2 - letters * ufc_cell_w(f) / 2;
  ufc_text(c, x, y, red, kUfcRed, f);
  x += ufc_text_w(red, f);
  ufc_text(c, x, y, " VS ", kUfcGrey, f);
  ufc_text(c, x + 4 * ufc_cell_w(f), y, blue, kUfcBlue, f);
}

inline void ufc_countdown(UfcCanvas &c, const UfcWeekIn &in, const UfcBout &b) {
  const bool wide = c.w >= 128, title = in.info != nullptr && in.info->title;
  const int cx = c.w / 2;
  const char *part = in.info != nullptr ? in.info->segment : "";
  char text[48], when[24], left[16];
  ufc_when_text(when, sizeof(when), b.start, in.now);
  ufc_left_text(left, sizeof(left), b.start, in.now);
  ufc_event_text(text, sizeof(text), in.card->name, wide ? 16 : 12);
  if (wide) {
    ufc_text_c(c, cx, 0, text, kUfcGold, UfcFont::F16);
    ufc_versus(c, 16, b);
    ufc_weight_text(text, sizeof(text), b.weight, title, 25);
    ufc_text_c(c, cx, 29, text, title ? kUfcGold : kUfcGrey, UfcFont::F8);
    // "EARLY PRELIMS SAT 10:00 PM" is a letter too long: PRELIMS
    char p[kUfcSegmentMax];
    ufc_fit(p, sizeof(p), part, 12);
    snprintf(text, sizeof(text), "%s%s%s", p, p[0] != '\0' ? " " : "", when);
    ufc_text_c(c, cx, 38, text, kUfcWhite, UfcFont::F8);
  } else {
    const bool big = ufc_text_w(text, UfcFont::F12) <= 64;
    ufc_text_c(c, cx, big ? 0 : 2, text, kUfcGold, big ? UfcFont::F12 : UfcFont::F8);
    ufc_fit(text, sizeof(text), ufc_name_or_tba(b.red), 12);
    ufc_text_c(c, cx, 12, text, kUfcRed, UfcFont::F8);
    ufc_fit(text, sizeof(text), ufc_name_or_tba(b.blue), 12);
    ufc_text_c(c, cx, 20, text, kUfcBlue, UfcFont::F8);
    ufc_fit(text, sizeof(text), title ? "TITLE FIGHT" : part, 12);
    ufc_text_c(c, cx, 30, text, title ? kUfcGold : kUfcGrey, UfcFont::F8);
    ufc_text_c(c, cx, 38, when, kUfcWhite, UfcFont::F8);
  }
  ufc_text_c(c, cx, 48, left, kUfcWhite, UfcFont::F16);
}

// One line of the tape: a value at each side and what it is between them,
// in the middle of the panel, else of the gap, else left out
inline void ufc_tape_row(UfcCanvas &c, int y, const char *l, const char *what, const char *r) {
  const bool wide = c.w >= 128;
  const UfcFont f = wide ? UfcFont::F12 : UfcFont::F8;
  if (l[0] == '\0')
    l = "--";
  if (r[0] == '\0')
    r = "--";
  const int x0 = (wide ? 2 : 0) + ufc_text_w(l, f), x1 = (wide ? c.w - 1 : 64) - ufc_text_w(r, f);
  ufc_text(c, wide ? 2 : 0, y, l, kUfcWhite, f);
  ufc_text(c, x1, y, r, kUfcWhite, f);
  const int w = ufc_text_w(what, UfcFont::F8);
  int x = c.w / 2 - w / 2;
  if (x < x0 + 1 || x + w > x1 - 1)
    x = x0 + (x1 - x0 - w + 1) / 2;
  if (x1 - x0 >= w + 2)
    ufc_text(c, x, wide ? y + 2 : y, what, kUfcGrey, UfcFont::F8);
}

// Both records for one line of a single panel: two with draws ("36-18-1",
// "24-10-2") are wider than it, and then the draws go
inline void ufc_tape_records(char (&l)[kUfcRecordMax], char (&r)[kUfcRecordMax]) {
  if (ufc_text_w(l, UfcFont::F8) + ufc_text_w(r, UfcFont::F8) <= 62)
    return;
  for (char *s : {l, r}) {
    char *first = strchr(s, '-');
    char *second = first != nullptr ? strchr(first + 1, '-') : nullptr;
    if (second != nullptr)
      *second = '\0';
  }
}

inline void ufc_tape(UfcCanvas &c, const UfcWeekIn &in, const UfcBout &b) {
  const bool wide = c.w >= 128;
  const UfcFighter *who[2] = {&b.red, &b.blue};
  const UfcTape *tape[2] = {in.red, in.blue};
  char record[2][kUfcRecordMax], height[2][8] = {}, reach[2][8] = {}, age[2][4] = {}, name[16];
  for (int i = 0; i < 2; i++) {
    const UfcTape &t = *tape[i];
    snprintf(record[i], sizeof(record[i]), "%s", who[i]->record);
    if (t.height != 0)
      snprintf(height[i], sizeof(height[i]), "%u'%u\"", t.height / 12u, t.height % 12u);
    // The inch mark only where there's room for it
    const char *inch = wide ? "\"" : "";
    if (t.reach % 10 != 0)
      snprintf(reach[i], sizeof(reach[i]), "%u.%u%s", t.reach / 10u % 100, t.reach % 10u, inch);
    else if (t.reach != 0)
      snprintf(reach[i], sizeof(reach[i]), "%u%s", t.reach / 10u % 100, inch);
    if (t.age != 0)
      snprintf(age[i], sizeof(age[i]), "%u", t.age % 100u);
    // The names over their sides; on one panel blue's is a line lower
    ufc_fit(name, sizeof(name), ufc_name_or_tba(*who[i]), 12);
    if (i == 0)
      ufc_text(c, wide ? 2 : 0, wide ? 1 : 0, name, kUfcRed, UfcFont::F8);
    else
      ufc_text_r(c, wide ? c.w - 1 : 64, wide ? 1 : 9, name, kUfcBlue, UfcFont::F8);
  }
  if (wide) {
    ufc_tape_row(c, 13, record[0], "RECORD", record[1]);
    ufc_tape_row(c, 26, height[0], "HEIGHT", height[1]);
    ufc_tape_row(c, 39, reach[0], "REACH", reach[1]);
    ufc_tape_row(c, 52, age[0], "AGE", age[1]);
    return;
  }
  ufc_tape_records(record[0], record[1]);
  ufc_tape_row(c, 22, record[0], "REC", record[1]);
  ufc_tape_row(c, 33, height[0], "HT", height[1]);
  ufc_tape_row(c, 44, reach[0], "RCH", reach[1]);
  ufc_tape_row(c, 55, age[0], "AGE", age[1]);
}

// ---- On a bigger screen ------------------------------------------------------

// A part of the canvas `w` x `h` from (x, y) to draw a scene in, as its own
inline UfcCanvas ufc_view(const UfcCanvas &c, int x, int y, int w, int h) {
  UfcCanvas v = c;
  const int stride = c.stride != 0 ? c.stride : c.w;
  v.px = c.px != nullptr ? c.px + (size_t) y * stride + x : nullptr;
  v.w = w, v.h = h, v.stride = stride;
  return v;
}

// A fighter's picture in a spot `side` pixels a side: the face, red's facing
// right and blue's left, or the 28 pixel flag in the middle of the spot
inline void ufc_week_pic(UfcCanvas &c, int x, int y, int side, const UfcWeekIn &in, int i) {
  if (in.faces)
    ufc_pic(c, x, y, in.pic[i], side, i == 1);
  else
    ufc_pic(c, x + (side - 28) / 2, y + (side - 28) / 2, in.pic[i], 28, false, 200);
}

// The square's countdown: the event, the faces with VS between them and the
// names under them, the weight class, the part of the card and when it
// starts, then the time to go in letters twice the size
inline void ufc_countdown_square(UfcCanvas &c, const UfcWeekIn &in, const UfcBout &b) {
  const bool title = in.info != nullptr && in.info->title;
  char text[48], when[24], left[16], p[kUfcSegmentMax];
  ufc_when_text(when, sizeof(when), b.start, in.now);
  ufc_left_text(left, sizeof(left), b.start, in.now);
  ufc_event_text(text, sizeof(text), in.card->name, 16);
  ufc_text_c(c, 64, 0, text, kUfcGold, UfcFont::F16);
  const UfcFighter *who[2] = {&b.red, &b.blue};
  for (int i = 0; i < 2; i++) {
    ufc_week_pic(c, i == 0 ? 0 : 80, 17, 48, in, i);
    ufc_fit(text, sizeof(text), ufc_name_or_tba(*who[i]), 12);
    ufc_name_c(c, 32 + i * 64, 66, text, i == 0 ? kUfcRed : kUfcBlue, 64);
  }
  ufc_text_c(c, 64, 36, "VS", kUfcGrey, UfcFont::F12);
  ufc_weight_text(text, sizeof(text), b.weight, title, 25);
  ufc_text_c(c, 64, 79, text, title ? kUfcGold : kUfcGrey, UfcFont::F8);
  ufc_fit(p, sizeof(p), in.info != nullptr ? in.info->segment : "", 12);
  snprintf(text, sizeof(text), "%s%s%s", p, p[0] != '\0' ? " " : "", when);
  ufc_text_c(c, 64, 87, text, kUfcWhite, UfcFont::F8);
  // At most 8 letters ("TOMORROW", "23H 59M"), 16 pixels each
  if ((int) strlen(left) * 16 <= c.w)
    ufc_text_big(c, 64, 96, left, kUfcWhite);
  else
    ufc_text_c(c, 64, 104, left, kUfcWhite, UfcFont::F16);
}

}  // namespace detail

// One frame before the card, for a bout ufc_before is true for. On the
// square the countdown has a layout of its own and the tape goes under the
// faces; on the strip both go between the faces at its ends.
inline void ufc_week_draw(UfcCanvas &c, const UfcWeekIn &in) {
  ufc_fill(c, 0, 0, c.w - 1, c.h - 1, 0x000000);
  const UfcBout &b = in.card->bout[in.bout];
  const bool tape = ufc_tape_turn(in);
  if (ufc_square(c)) {
    if (!tape) {
      detail::ufc_countdown_square(c, in, b);
      return;
    }
    // The faces with VS between them, the tape's names and rows under them
    for (int i = 0; i < 2; i++)
      detail::ufc_week_pic(c, i == 0 ? 0 : 80, 0, 48, in, i);
    ufc_text_c(c, 64, 18, "VS", kUfcGrey, UfcFont::F12);
    UfcCanvas under = detail::ufc_view(c, 0, 56, c.w, 64);
    detail::ufc_tape(under, in, b);
    return;
  }
  UfcCanvas v = c;
  if (ufc_fills(c)) {
    // The faces at the ends, the two panel scene in the 144 pixels between
    detail::ufc_week_pic(c, 0, 0, 56, in, 0);
    detail::ufc_week_pic(c, c.w - 56, 0, 56, in, 1);
    v = detail::ufc_view(c, 56, 0, c.w - 112, c.h);
  }
  if (tape)
    detail::ufc_tape(v, in, b);
  else
    detail::ufc_countdown(v, in, b);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
