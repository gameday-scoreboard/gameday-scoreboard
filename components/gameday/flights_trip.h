// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's trip look: the plane's route as a line from the airport
// it left to the one it flies to, the plane on the line as far along as it
// has flown, and where it is in the flight: "Climbing out of DFW",
// "Cruising", "Landing at DAL in 6 min". Under that the time left to the
// destination, or where it came from once it is landing, and the altitude.
// Only for a plane whose route is known and fits it (route_fits); without one
// the look draws the board's card instead (flights_looks.h).
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "flights_board.h"

// Built for size, as flights.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// Climbing within this of the airport it left is climbing out of it; descending
// within this of where it flies to is landing there. A jet at cruise starts down
// about 180 km out (three miles for every thousand feet).
constexpr float kFlTripNearKm = 250.0f;
// Slower than this the time to go isn't worth saying (a plane taxiing).
constexpr float kFlTripMinKt = 50.0f;
// Below this and near an end, a plane reading level is still landing or
// climbing out: approaches and departures fly level stretches, and some
// receivers send no climb rate (an A319 at 550 ft a minute from DFW read 0).
constexpr int32_t kFlTripLowFt = 10000;

// FLYING: no altitude and no climb rate, so it could be at cruise or on approach
enum class FlPhase : uint8_t { GROUND, CLIMB_OUT, CLIMB, CRUISE, DESCEND, LANDING, FLYING };

struct FlTrip {
  float done{0};        // how far along the route, 0 at the start to 1 at the end
  float from_km{0};     // flown, in a straight line from where it left
  float to_km{0};       // left to fly, in a straight line
  float eta_s{NAN};     // at the plane's ground speed; NaN when unknown or slow
  FlPhase phase{FlPhase::CRUISE};
};

// Where the plane is in its trip. The route's ends are known (route_fits
// checked them).
inline FlTrip fl_trip(const Route &r, const Plane &p) {
  FlTrip t;
  // haversine_km's clamp turns a NaN into half the earth, so check first
  for (float v : {r.from_lat, r.from_lon, r.to_lat, r.to_lon, p.lat, p.lon})
    if (!std::isfinite(v))
      return t;
  t.from_km = haversine_km(r.from_lat, r.from_lon, p.lat, p.lon);
  t.to_km = haversine_km(p.lat, p.lon, r.to_lat, r.to_lon);
  const float sum = t.from_km + t.to_km;
  t.done = sum > 0 ? t.from_km / sum : 0;
  if (std::isfinite(p.gs_kt) && p.gs_kt >= kFlTripMinKt)
    t.eta_s = t.to_km / (p.gs_kt * kKmPerNm) * 3600.0f;
  // The climb rate counts without an altitude: some feeds send one and not the other
  const int dir = vrate_dir(p.vrate_fpm);
  const bool near_from = t.from_km <= t.to_km && t.from_km < kFlTripNearKm;
  const bool near_to = t.to_km < t.from_km && t.to_km < kFlTripNearKm;
  const bool low = p.alt_ft != kAltUnknown && p.alt_ft < kFlTripLowFt;
  if (p.ground)
    t.phase = FlPhase::GROUND;
  else if (dir > 0)
    t.phase = near_from ? FlPhase::CLIMB_OUT : FlPhase::CLIMB;
  else if (dir < 0)
    t.phase = near_to ? FlPhase::LANDING : FlPhase::DESCEND;
  else if (low && near_to)
    t.phase = FlPhase::LANDING;
  else if (low && near_from)
    t.phase = FlPhase::CLIMB_OUT;
  else if (p.alt_ft == kAltUnknown)
    t.phase = FlPhase::FLYING;
  // Low and not near where it lands, the plane is climbing out or coming down
  // at a stop: still slow, and its speed would make a three hour flight read six.
  if (low && !near_to)
    t.eta_s = NAN;
  return t;
}

// Time to go, "1h 52m", "2h" or "6 min"; narrow: "1h52m", "6m". At least a
// minute.
inline const char *fl_eta_text(char *out, size_t n, float secs, bool narrow) {
  long m = lroundf(secs / 60.0f);
  m = m < 1 ? 1 : m;
  if (m < 60)
    snprintf(out, n, narrow ? "%ldm" : "%ld min", m);
  else if (m % 60 == 0)
    snprintf(out, n, "%ldh", m / 60);
  else
    snprintf(out, n, narrow ? "%ldh%ldm" : "%ldh %ldm", m / 60, m % 60);
  return out;
}

// The phase line. Narrow is the 64-pixel screen's, without the airport.
inline const char *fl_phase_text(char *out, size_t n, const FlTrip &t, const Route &r, bool narrow) {
  char eta[16];
  switch (t.phase) {
    case FlPhase::GROUND:
      snprintf(out, n, narrow ? "On ground" : "On the ground at %s", t.done < 0.5f ? r.from : r.to);
      break;
    case FlPhase::CLIMB_OUT:
      snprintf(out, n, narrow ? "Climbing out" : "Climbing out of %s", r.from);
      break;
    case FlPhase::CLIMB:
      snprintf(out, n, "Climbing");
      break;
    case FlPhase::CRUISE:
      snprintf(out, n, "Cruising");
      break;
    case FlPhase::FLYING:
      snprintf(out, n, "In flight");
      break;
    case FlPhase::DESCEND:
      snprintf(out, n, "Descending");
      break;
    case FlPhase::LANDING:
      if (narrow)
        snprintf(out, n, "Landing");
      else if (std::isfinite(t.eta_s)) {
        fl_eta_text(eta, sizeof(eta), t.eta_s, false);
        // A label holds 24 letters: a four-letter code and "12 min" are one too many
        snprintf(out, n, "Landing at %s in %s", r.to, eta);
        if (strlen(out) > 24)
          snprintf(out, n, "Landing in %s", eta);
      } else
        snprintf(out, n, "Landing at %s", r.to);
      break;
  }
  return out;
}

// The line under it: "ATL in 1h 52m", or "From LAX" once the phase line names
// where it lands. Narrow always gives the time to go: its phase line is short.
inline const char *fl_trip_line(char *out, size_t n, const FlTrip &t, const Route &r, bool narrow) {
  char eta[16];
  const bool there = t.phase == FlPhase::LANDING || (t.phase == FlPhase::GROUND && t.done >= 0.5f);
  if (there && !narrow)
    snprintf(out, n, "From %s", r.from);
  else if (t.phase == FlPhase::GROUND)
    snprintf(out, n, there ? "At %s" : "To %s", r.to);
  else if (std::isfinite(t.eta_s)) {
    snprintf(out, n, "%s in %s", r.to, fl_eta_text(eta, sizeof(eta), t.eta_s, narrow));
    // A single module holds 12 letters: "EGLL in 1h14m" goes without the "in"
    if (narrow && strlen(out) > 12)
      snprintf(out, n, "%s %s", r.to, eta);
  } else
    snprintf(out, n, "To %s", r.to);
  return out;
}

// ---- Pieces ----------------------------------------------------------------

// The route from x0 to x1 with its middle at y: a code at each end in `font`,
// the part flown in gold, the rest in grey dots, and the plane as an arrow
// between them. Two codes that leave the line under 16 pixels go down a font.
inline void flt_route(F1Frame &f, int x0, int x1, int y, const Route &r, float done, F1Font font) {
  while (font != F1Font::F8 && x1 - x0 - flb_w(r.from, font) - flb_w(r.to, font) < 16 + 8)
    font = (F1Font) ((uint8_t) font - 1);
  const int top = y - f1_cell_h(font) / 2;
  flb_text(f, x0, top, r.from, kFlWhite, font);
  flb_text(f, x1, top, r.to, kFlWhite, font, F1Align::RIGHT);

  const bool big = font == F1Font::F16 || font == F1Font::F32;
  const int head = big ? 6 : 4, half = big ? 3 : 2;
  const int a = x0 + flb_w(r.from, font) + 3, b = x1 - flb_w(r.to, font) - 3;
  done = done < 0 ? 0 : done > 1 ? 1 : done;
  // The arrow's tip: at the start it sits just past the line's first pixel,
  // at the end against the destination's code
  const int tip = a + head - 1 + (int) lroundf(done * (float) (b - a - head + 1));
  for (int x = a; x <= tip - head; x += 2)
    f1_px(f, x, y, kFlGold);
  for (int x = b; x > tip + 1; x -= 3)
    f1_px(f, x, y, kFlGrey);
  for (int i = 0; i < head; i++) {
    const int k = i * half / (head - 1);
    f1_line(f, tip - i, y - k, tip - i, y + k, kFlWhite);
  }
  // The wings: a short bar across the arrow's middle
  if (big)
    f1_line(f, tip - head / 2, y - half - 1, tip - head / 2, y + half + 1, kFlWhite);
}

// A dotted line across the screen.
inline void flt_rule(F1Frame &f, int y) {
  for (int x = 0; x < f.w; x += 2)
    f1_px(f, x, y, kFlDim);
}

// The plane's label in `font` at the left, red in an emergency, and its type at
// the right in the biggest font up to `tf` that fits beside it.
inline void flt_head(F1Frame &f, const Plane &p, int y, F1Font font, F1Font tf) {
  const char *label = plane_label(p);
  flb_text(f, 1, y, label, p.emergency ? kFlRed : kFlWhite, font);
  char type[24];
  plane_type_name(type, sizeof(type), p.type, false);
  const int room = f.w - 2 - flb_w(label, font) - 5;
  tf = flb_fit(type, room, tf);
  if (flb_w(type, tf) <= room)
    flb_text(f, f.w - 1, y + (f1_cell_h(font) - f1_cell_h(tf)) / 2, type, kFlLight, tf, F1Align::RIGHT);
}

// ---- The trip --------------------------------------------------------------

// One module: the label and type, the route, then the phase, the time to go
// and the altitude, each a line of its own.
inline void flt_64(F1Frame &f, const FlScene &s, const FlTrip &t) {
  const Plane &p = s.sky->p[s.card];
  const Route &r = *s.route;
  char text[32];
  flt_head(f, p, 0, F1Font::F8, F1Font::F8);
  flt_route(f, 0, 63, 16, r, t.done, F1Font::F12);
  flt_rule(f, 25);
  fl_phase_text(text, sizeof(text), t, r, true);
  const F1Font pf = flb_fit(text, 64, F1Font::F12);
  flb_text(f, 1, 27 + (12 - f1_cell_h(pf)) / 2, text, kFlCyan, pf);
  flb_text(f, 1, 42, fl_trip_line(text, sizeof(text), t, r, true), kFlWhite, F1Font::F8);
  flb_text(f, 1, 52, alt_text(text, sizeof(text), p, s.metric), kFlGrey, F1Font::F8);
}

// 128, 192 or 256 wide: the line under the phase has the time to go at the
// left and the altitude at the right, when both fit.
inline void flt_wide(F1Frame &f, const FlScene &s, const FlTrip &t) {
  const Plane &p = s.sky->p[s.card];
  const Route &r = *s.route;
  char text[32], alt[24];
  flt_head(f, p, 0, F1Font::F16, F1Font::F12);
  flt_route(f, 1, f.w - 2, 26, r, t.done, F1Font::F16);
  flt_rule(f, 37);
  fl_phase_text(text, sizeof(text), t, r, false);
  const F1Font pf = flb_fit(text, f.w - 2, f.w >= 256 ? F1Font::F16 : F1Font::F12);
  flb_text(f, 1, 40 + (f.w >= 256 ? 0 : (12 - f1_cell_h(pf)) / 2), text, kFlCyan, pf);
  fl_trip_line(text, sizeof(text), t, r, false);
  alt_text(alt, sizeof(alt), p, s.metric);
  const int y = 56;
  flb_text(f, 1, y, text, kFlWhite, F1Font::F8);
  if (!p.ground && flb_w(text, F1Font::F8) + 10 + flb_w(alt, F1Font::F8) <= f.w - 2)
    flb_text(f, f.w - 1, y, alt, kFlGrey, F1Font::F8, F1Align::RIGHT);
}

// Two rows of two: the cities under the codes, and the speed and where the
// plane is from home at the bottom.
inline void flt_128x128(F1Frame &f, const FlScene &s, const FlTrip &t) {
  const Plane &p = s.sky->p[s.card];
  const Route &r = *s.route;
  char text[32];
  flt_head(f, p, 2, F1Font::F16, F1Font::F12);
  flt_route(f, 1, 126, 36, r, t.done, F1Font::F16);
  flb_city_text(f, 1 + flb_w(r.from, F1Font::F16) / 2, 47, r.from, 1, 127);
  flb_city_text(f, 126 - flb_w(r.to, F1Font::F16) / 2, 47, r.to, 1, 127);
  flt_rule(f, 60);
  fl_phase_text(text, sizeof(text), t, r, false);
  flb_text(f, 1, 64, text, kFlCyan, flb_fit(text, 126, F1Font::F12));
  flb_text(f, 1, 80, fl_trip_line(text, sizeof(text), t, r, false), kFlWhite, F1Font::F12);
  const FlbLines l = flb_lines(s, false);
  flb_altitude(f, 1, 96, l.alt, l.dir, F1Font::F12);
  flb_value(f, 126 - flb_value_w(l.speed, F1Font::F12), 96, l.speed, F1Font::F12);
  flb_text(f, 64, 116, l.where, l.where_rgb, F1Font::F8, F1Align::CENTER);
}

inline void fl_trip_look(F1Frame &f, const FlScene &s) {
  fl_frame_clear(f);
  const FlTrip t = fl_trip(*s.route, s.sky->p[s.card]);
  if (f.h >= 128)
    flt_128x128(f, s, t);
  else if (f.w >= 128)
    flt_wide(f, s, t);
  else
    flt_64(f, s, t);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
