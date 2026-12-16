// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the Flights page draws with no plane within the owner's distance,
// and while the Space Station passes over: the radar looking farther out,
// the clock, and the station (the weather is the Weather page's own
// drawing, pages/flights.yaml). Each fills a frame as the looks do.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "flights_iss.h"
#include "flights_radar.h"

// Built for size, as flights.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// ---- The choice ------------------------------------------------------------

enum class FlEmpty : uint8_t { MESSAGE, FARTHER, WEATHER, CLOCK };

// What the page shows with no plane within the distance: the owner's pick
// (flempty: 0 farther out, 1 the weather, 2 the clock) when it can be
// drawn, else the message that says so. far: the last read looked farther
// out; forecast: a fresh forecast is in; clock: the time is set.
inline FlEmpty fl_empty_screen(uint8_t pick, bool far, bool forecast, bool clock) {
  if (pick == 1)
    return forecast ? FlEmpty::WEATHER : FlEmpty::MESSAGE;
  if (pick == 2)
    return clock ? FlEmpty::CLOCK : FlEmpty::MESSAGE;
  return far ? FlEmpty::FARTHER : FlEmpty::MESSAGE;
}

// Whether the reads after this one look farther out: farther out is picked
// and no plane in the read is within near_km. A far read holds the planes
// within the distance too, so one coming in ends it.
inline bool fl_far_after(uint8_t pick, const Sky &read, float near_km) {
  if (pick != 0)
    return false;
  for (uint8_t i = 0; i < read.n; i++)
    if (read.p[i].dist_km <= near_km)
      return false;
  return true;
}

// The card after a read: pick_card's pick among the planes within near_km
// only, so a plane first heard while looking farther out takes the card
// when it comes within the distance, and its time on the card (a rare
// plane's banner, flights_rare.h) starts then. card is the card's address
// ("" for none) and card_ms when it took the card; now is the read's time.
// Returns the card's index in read, -1 for none.
inline int fl_card_after(const Sky &read, float near_km, char (&card)[8], uint32_t &card_ms, uint32_t now,
                         FlRareMode mode, FlRareKind kind) {
  const int i = pick_card(read, card, mode, kind, near_km);
  if (i < 0) {
    card[0] = '\0';
  } else if (strcmp(read.p[i].hex, card) != 0) {
    memcpy(card, read.p[i].hex, sizeof(card));
    card_ms = now;
  }
  return i;
}

// The plane whose route is looked up: the card's, else while looking
// farther out the nearest plane in the read, the one the far look draws
// (fl_quiet). -1 for none.
inline int fl_route_plane(const Sky &read, int card, bool far) {
  if (card >= 0)
    return card;
  return far && read.n > 0 ? 0 : -1;
}

// The line under "Quiet sky" when looking farther out finds no plane to
// show. read_km is how far the read on hand went: until a read has gone out
// to far_km, saying nothing is within it would be a guess, so it says where
// the next read looks ("Looking out 50 mi").
inline void fl_far_none(char *out, size_t n, const char *far, float read_km, float far_km) {
  snprintf(out, n, read_km + 0.5f < far_km ? "Looking out %s" : "No planes within %s", far);
}

// The planes within the distance, for under the Space Station and the
// clock: "No planes within 10 mi", "3 planes within 10 mi"; on one panel
// "Quiet sky", "3 planes".
inline void fl_planes_line(char *out, size_t n, uint8_t planes, const char *radius, bool wide) {
  if (!wide)
    snprintf(out, n, planes == 0 ? "Quiet sky" : planes == 1 ? "1 plane" : "%u planes", (unsigned) planes);
  else if (planes == 0)
    snprintf(out, n, "No planes within %s", radius);
  else
    snprintf(out, n, "%u plane%s within %s", (unsigned) planes, planes == 1 ? "" : "s", radius);
}

// ---- Looking farther out ---------------------------------------------------

// The radar out to s.radius_km (the far distance, "50 mi" in far), the
// nearest plane in gold, and "Quiet sky" with what it found beside or under
// it. s.card is that plane.
inline void fl_quiet(F1Frame &f, const FlScene &s, const char *far) {
  fl_frame_clear(f);
  const Plane &p = s.sky->p[s.card];
  const bool square = f.h >= 128, small = f.w < 128;
  const FlrScope sc = square ? FlrScope{64, 46, 44, 6} : small ? FlrScope{32, 22, 21, 5} : FlrScope{31, 32, 30, 5};
  flr_scope(f, sc, s.ms);
  char where[24], t[32];
  where_text(where, sizeof(where), p, s.metric);
  const uint32_t gold = p.emergency ? kFlRed : kFlGold;
  if (small) {
    f1_rect(f, 0, 46, 63, 46, kFlDim);
    f1_text(f, 1, 47, "Quiet", kFlGrey);  // "Quiet sky" runs into the distance on 64 px
    snprintf(t, sizeof(t), "%s", far);
    flr_tight(t);
    f1_text(f, 63, 47, t, kFlGrey, F1Font::F8, F1Align::RIGHT);
    f1_text(f, 1, 56, plane_label(p), gold);
    dist_text(t, sizeof(t), p.dist_km, s.metric);
    flr_tight(t);
    f1_text(f, 63, 56, t, kFlWhite, F1Font::F8, F1Align::RIGHT);
  } else if (square) {
    f1_rect(f, 0, 93, 127, 93, kFlDim);
    snprintf(t, sizeof(t), "Quiet sky, out %s", far);
    f1_text(f, 1, 95, t, kFlGrey);
    f1_text(f, 1, 104, plane_label(p), gold, F1Font::F12);
    f1_text(f, 127, 106, where, kFlWhite, F1Font::F8, F1Align::RIGHT);
    if (s.route != nullptr) {
      snprintf(t, sizeof(t), "%s > %s", s.route->from, s.route->to);
      f1_text(f, 1, 119, t, kFlWhite);
    }
  } else {
    f1_text(f, 67, 0, "Quiet sky", kFlGrey);
    f1_text(f, 67, 10, "Looking", kFlLight);
    snprintf(t, sizeof(t), "out %s", far);
    f1_text(f, 67, 18, t, kFlLight);
    f1_text(f, 67, 30, plane_label(p), gold, flr_fit(plane_label(p), 61, F1Font::F12));
    f1_text(f, 67, 44, where, kFlWhite);
    if (s.route != nullptr) {
      snprintf(t, sizeof(t), "%s > %s", s.route->from, s.route->to);
      f1_text(f, 67, 54, t, kFlWhite);
    }
  }
  flr_planes(f, sc, s);
}

// ---- The clock -------------------------------------------------------------

// "Monday, Dec 14" on two panels, "Mon Dec 14" on one. wday 0 is Sunday,
// month 1 January.
inline void fl_date_text(char *out, size_t n, int wday, int month, int mday, bool wide) {
  static const char *const kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  static const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  if (wday < 0 || wday > 6 || month < 1 || month > 12) {
    if (n > 0)
      out[0] = '\0';
    return;
  }
  if (wide)
    snprintf(out, n, "%s, %s %d", kDays[wday], kMonths[month - 1], mday);
  else
    snprintf(out, n, "%.3s %s %d", kDays[wday], kMonths[month - 1], mday);
}

// The time with AM or PM, as the Clock page has it, the date under it and
// what the planes are doing at the bottom (quiet, "No planes within 10 mi").
inline void fl_clock(F1Frame &f, int hour, int minute, const char *date, const char *quiet) {
  fl_frame_clear(f);
  char t[8];
  snprintf(t, sizeof(t), "%d:%02d", hour % 12 == 0 ? 12 : hour % 12, minute);
  const char *ampm = hour < 12 ? "AM" : "PM";
  const bool small = f.w < 128;
  const F1Font tf = small ? F1Font::F16 : F1Font::F32, af = small ? F1Font::F8 : F1Font::F16;
  const int tw = f1_text_w(t, tf), total = tw + 2 + f1_text_w(ampm, af);
  const int x0 = (f.w - total) / 2, y0 = small ? 10 : f.h / 2 - 28;
  f1_text(f, x0, y0, t, kFlWhite, tf);
  f1_text(f, x0 + tw + 2, y0 + f1_cell_h(tf) - f1_cell_h(af), ampm, kFlLight, af);
  const F1Font df = small ? F1Font::F8 : F1Font::F12;
  f1_text(f, f.w / 2, y0 + f1_cell_h(tf) + 4, date, kFlLight, df, F1Align::CENTER);
  f1_text(f, f.w / 2, f.h - 9, quiet, kFlGrey, F1Font::F8, F1Align::CENTER);
}

// ---- The Space Station -----------------------------------------------------

// The station from below: its body at x, y, the solar panels either side,
// `half` pixels across each.
inline void fl_iss_mark(F1Frame &f, int x, int y, int half) {
  constexpr uint32_t kPanel = 0x2050D0;
  f1_rect(f, x - 2 - half, y - half / 2, x - 3, y + half / 2, kPanel);
  f1_rect(f, x + 3, y - half / 2, x + 2 + half, y + half / 2, kPanel);
  f1_rect(f, x - 2, y, x + 2, y, kFlLight);
  f1_rect(f, x - 1, y - 1, x + 1, y + 1, kFlWhite);
}

// A few fixed stars, and the station's trail behind it to the lower left.
inline void fl_iss_sky(F1Frame &f, int x, int y, int w, int h) {
  static const uint8_t kStars[][2] = {{6, 10}, {40, 6}, {44, 46}, {12, 50}, {30, 40}, {3, 30}};
  for (const auto &st : kStars)
    if (st[0] < w && st[1] < h)
      f1_px(f, st[0], st[1], kFlGrey);
  for (int i = 4; i < 26; i += 2)
    f1_px(f, x - 2 - i, y + 4 + i * 2 / 3, f1_dim(kFlLight, (uint32_t) (230 - i * 8)));
}

// "ISS overhead", "Space station", where to look and whether it is bright,
// with the planes line (quiet: "No planes within 10 mi", "3 planes within
// 10 mi") along the bottom on two panels.
inline void fl_iss(F1Frame &f, const IssLook &l, const char *quiet) {
  fl_frame_clear(f);
  char look[32], up[16];
  const bool small = f.w < 128;
  iss_look_text(l, !small, look, sizeof(look), up, sizeof(up));
  const char *seen = iss_seen_text(l);
  const uint32_t seen_rgb = l.bright ? kFlWhite : kFlGrey;
  if (small) {
    fl_iss_mark(f, 48, 7, 6);
    f1_text(f, 1, 0, "ISS", kFlWhite, F1Font::F16);
    f1_text(f, 1, 17, "overhead", kFlLight);
    f1_text(f, 1, 28, look, kFlCyan);
    f1_text(f, 1, 37, up, kFlCyan);
    f1_text(f, 1, 49, seen, seen_rgb);
    return;
  }
  fl_iss_sky(f, 24, 15, 50, 47);
  fl_iss_mark(f, 24, 15, 7);
  f1_text(f, 52, 0, "ISS", kFlWhite, F1Font::F16);
  f1_text(f, 80, 5, "overhead", kFlLight);
  f1_text(f, 52, 18, "Space station", kFlGold);
  f1_text(f, 52, 28, look, kFlCyan);
  f1_text(f, 52, 38, seen, seen_rgb);
  f1_rect(f, 0, 48, f.w - 1, 48, kFlDim);
  f1_text(f, 1, 52, quiet, kFlGrey);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
