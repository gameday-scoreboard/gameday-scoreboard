// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's board look: an airport departure board for one plane. A
// bar in the airline's colors with its name, the route big in gold, the
// altitude and speed as big numbers, and when the plane passes overhead. The
// square adds the next two planes.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "flights_scene.h"

// Built for size, as flights.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// ---- Tables ----------------------------------------------------------------

// The bar, and the two stripes under it.
struct FlbPaint {
  char code[4];  // the airline's ICAO code, as in kAirlines
  uint32_t bar, hi, lo;
};

// From each airline's livery. The darkest navies, greens and browns are a
// step brighter than the paint so the bar doesn't look black on the LEDs.
// Regional airlines that fly in one partner's paint have the partner's colors.
static const FlbPaint kFlbPaints[] = {
    // US
    {"AAL", 0x0078D2, 0xFFFFFF, 0xC30019},
    {"ENY", 0x0078D2, 0xFFFFFF, 0xC30019},
    {"JIA", 0x0078D2, 0xFFFFFF, 0xC30019},
    {"PDT", 0x0078D2, 0xFFFFFF, 0xC30019},
    {"UAL", 0x0033A0, 0x69B3E7, 0xFFFFFF},
    {"GJS", 0x0033A0, 0x69B3E7, 0xFFFFFF},
    {"UCA", 0x0033A0, 0x69B3E7, 0xFFFFFF},
    {"ASH", 0x0033A0, 0x69B3E7, 0xFFFFFF},
    {"DAL", 0x004A90, 0xE3132C, 0x9B1631},
    {"EDV", 0x004A90, 0xE3132C, 0x9B1631},
    {"SWA", 0x304CB2, 0xFFBF27, 0xD5152E},
    {"ASA", 0x01558A, 0xC0D731, 0x2A8CC4},
    {"QXE", 0x01558A, 0xC0D731, 0x2A8CC4},
    {"JBU", 0x0A3F96, 0x6CACE4, 0xFFFFFF},
    {"NKS", 0xFFEC00, 0x000000, 0xFFEC00},
    {"FFT", 0x00784E, 0xFFFFFF, 0x8DC63F},
    {"AAY", 0x02569B, 0xFBCE21, 0xFF9801},
    {"HAL", 0x4B3A9E, 0xCE0C88, 0xF0643C},
    {"SCX", 0x003E7E, 0xF26722, 0xFFFFFF},
    {"VXP", 0x502E90, 0x1CBED1, 0xFFCE04},
    {"MXY", 0x1E4FBF, 0x8FD3F5, 0xFFFFFF},
    // These two fly in several partners' paint, so the colors are their own logos'.
    {"SKW", 0x1C4E9C, 0xFEC92B, 0xFFFFFF},
    {"RPA", 0xC8102E, 0xFFFFFF, 0x3A6078},
    // Cargo
    {"FDX", 0x4D148C, 0xFF6600, 0xFFFFFF},
    {"UPS", 0x5A3015, 0xFFB500, 0x8A5A20},
    // Canada and Mexico
    {"ACA", 0xD8102A, 0xFFFFFF, 0x505050},
    {"JZA", 0xD8102A, 0xFFFFFF, 0x505050},
    {"ROU", 0xA6192E, 0xFFFFFF, 0xE4002B},
    {"WJA", 0x00958F, 0xFFFFFF, 0x1F5FA0},
    {"TSC", 0x0072CE, 0x5BC2E7, 0xFFFFFF},
    {"POE", 0x24508A, 0xFFFFFF, 0x8FA6C4},
    {"AMX", 0x16409C, 0xE4002B, 0xFFFFFF},
    // Europe
    {"BAW", 0x1D4F9C, 0xFFFFFF, 0xEB2226},
    {"VIR", 0xDA0630, 0xFFFFFF, 0x6B2C91},
    {"EZY", 0xFF6600, 0xFFFFFF, 0xFF6600},
    {"EJU", 0xFF6600, 0xFFFFFF, 0xFF6600},
    {"RYR", 0x073590, 0xF1C933, 0xFFFFFF},
    {"DLH", 0x123C8C, 0xFFAD00, 0xFFFFFF},
    {"AFR", 0x0F3C8C, 0xFFFFFF, 0xED1C24},
    {"KLM", 0x00A1DE, 0xFFFFFF, 0x00508F},
    {"IBE", 0xD7192D, 0xFFB81C, 0xFFFFFF},
    {"ITY", 0x0A5FB4, 0x009246, 0xCE2B37},
    {"SAS", 0x1A3AA8, 0xFFFFFF, 0x8A9CC0},
    {"SWR", 0xE30614, 0xFFFFFF, 0xE30614},
    {"AUA", 0xD81E05, 0xFFFFFF, 0xD81E05},
    {"EIN", 0x00788A, 0x3DB54A, 0xFFFFFF},
    {"TAP", 0x00A651, 0xE4002B, 0xFFFFFF},
    {"FIN", 0x1A2E9C, 0xFFFFFF, 0x6F86D6},
    {"ICE", 0x16339C, 0xFFB81C, 0xFFFFFF},
    {"THY", 0xC70A0C, 0xFFFFFF, 0xC70A0C},
    {"EWG", 0x9E1B5B, 0x00B4E6, 0xFFFFFF},
    {"VLG", 0xFFCC00, 0x909090, 0xFFFFFF},
    {"WZZ", 0xC6007E, 0x3C3CC8, 0xFFFFFF},
};
// A private plane, or an airline with no row above.
static const FlbPaint kFlbPlain = {"", 0x484848, 0x909090, 0x606060};

inline const FlbPaint &flb_paint(const char *call) {
  if (airline_short(call) != nullptr)
    for (const FlbPaint &a : kFlbPaints)
      if (memcmp(a.code, call, 3) == 0)
        return a;
  return kFlbPlain;
}

// The city of each busy airport by IATA code, laid out as kAirlines is. At
// most 11 letters, so two fit side by side on the square; only San Francisco
// is longer.
constexpr char kFlbCities[] =
    // US
    "ATLAtlanta\0" "DFWDallas\0" "DALDallas\0" "DENDenver\0" "ORDChicago\0" "MDWChicago\0" "LAXLos Angeles\0"
    "JFKNew York\0" "LGANew York\0" "EWRNewark\0" "CLTCharlotte\0" "LASLas Vegas\0" "MCOOrlando\0" "MIAMiami\0"
    "FLLLauderdale\0" "PHXPhoenix\0" "SEASeattle\0" "IAHHouston\0" "HOUHouston\0" "SFOSan Francisco\0"
    "BOSBoston\0" "MSPMinneapolis\0" "DTWDetroit\0" "PHLPhilly\0" "BWIBaltimore\0" "DCAWashington\0"
    "IADWashington\0" "SANSan Diego\0" "SLCSalt Lake\0" "TPATampa\0" "PDXPortland\0" "HNLHonolulu\0"
    "STLSt. Louis\0" "MCIKansas City\0" "AUSAustin\0" "SATSan Antonio\0" "BNANashville\0" "MSYNew Orleans\0"
    "RDURaleigh\0" "SMFSacramento\0" "SJCSan Jose\0" "OAKOakland\0" "CLECleveland\0" "PITPittsburgh\0"
    "CVGCincinnati\0" "CMHColumbus\0" "INDIndy\0" "MEMMemphis\0" "SDFLouisville\0" "ANCAnchorage\0"
    // Canada and Mexico
    "YYZToronto\0" "YVRVancouver\0" "YULMontreal\0" "YYCCalgary\0" "YEGEdmonton\0" "YOWOttawa\0"
    "MEXMexico City\0" "CUNCancun\0"
    // Europe
    "LHRLondon\0" "LGWLondon\0" "STNLondon\0" "MANManchester\0" "EDIEdinburgh\0" "DUBDublin\0" "CDGParis\0"
    "ORYParis\0" "AMSAmsterdam\0" "FRAFrankfurt\0" "MUCMunich\0" "BERBerlin\0" "MADMadrid\0" "BCNBarcelona\0"
    "PMIPalma\0" "LISLisbon\0" "FCORome\0" "MXPMilan\0" "ATHAthens\0" "ZRHZurich\0" "GVAGeneva\0" "VIEVienna\0"
    "BRUBrussels\0" "CPHCopenhagen\0" "ARNStockholm\0" "OSLOslo\0" "HELHelsinki\0" "WAWWarsaw\0" "ISTIstanbul\0"
    "KEFReykjavik\0";

// "" for an airport the table doesn't have.
inline const char *flb_city(const char *code) {
  if (strlen(code) == 3)
    for (const char *e = kFlbCities; *e; e += strlen(e) + 1)
      if (memcmp(e, code, 3) == 0)
        return e + 3;
  return "";
}

// ---- Pieces ----------------------------------------------------------------

inline int flb_w(const char *s, F1Font font) { return (int) strlen(s) * f1_cell_w(font); }

// f1_text spreads a 5x8 line with "-7" in it by a pixel a letter, for signed
// gaps. "777-300ER" must keep the font's own spacing to fit under the plane.
inline void flb_text(F1Frame &f, int x, int y, const char *s, uint32_t rgb, F1Font font,
                     F1Align a = F1Align::LEFT) {
  const int w = flb_w(s, font);
  f1_text(f, a == F1Align::LEFT ? x : a == F1Align::CENTER ? x - w / 2 : x - w, y, s, rgb, font);
  if (f.nt > 0)
    f.t[f.nt - 1].space = 0;
}

// The biggest font, from `font` down, that s fits `room` pixels in.
inline F1Font flb_fit(const char *s, int room, F1Font font) {
  while (font != F1Font::F8 && flb_w(s, font) > room)
    font = (F1Font) ((uint8_t) font - 1);
  return font;
}

// The airline's bar, h rows high, and the stripes under it, `hi` rows and
// one. The plane's label is at the right, or alone at the left for a plane
// with no airline. A single panel has room for one of the two: the airline,
// unless its name is too long or the plane has an emergency.
inline void flb_head(F1Frame &f, const Plane &p, int h, int hi, F1Font font) {
  const FlbPaint &c = flb_paint(p.call);
  f1_rect(f, 0, 0, f.w - 1, h - 1, c.bar);
  f1_rect(f, 0, h, f.w - 1, h + hi - 1, c.hi);
  f1_rect(f, 0, h + hi, f.w - 1, h + hi, c.lo);

  const char *label = plane_label(p), *airline = airline_short(p.call);
  char name[20]{};
  for (int i = 0; airline != nullptr && airline[i] && i < (int) sizeof(name) - 1; i++)
    name[i] = airline[i] >= 'a' && airline[i] <= 'z' ? (char) (airline[i] - 32) : airline[i];
  const bool both = f.w >= 128;
  if (!both && (p.emergency || flb_w(name, F1Font::F8) > f.w - 4))
    name[0] = '\0';

  int x = 2;
  F1Font lf = font;
  if (name[0]) {
    font = flb_fit(name, f.w - (both ? flb_w(label, F1Font::F8) + 10 : 4), font);
    flb_text(f, 2, (h - f1_cell_h(font) + 1) / 2, name, f1_ink(c.bar), font);
    if (!both)
      return;
    lf = F1Font::F8;
    x = f.w - 2 - flb_w(label, lf);
  }
  const int y = (h - f1_cell_h(lf) + 1) / 2;
  // Red reads on black; on a red or blue bar it doesn't
  if (p.emergency)
    f1_rect(f, x - 2, 0, x + flb_w(label, lf) + 1, h - 1, 0x000000);
  flb_text(f, x, y, label, p.emergency ? kFlRed : f1_ink(c.bar), lf);
}

// The route from x0 to x1: a code at each end and a dotted arrow between. Two
// four-letter codes that leave no room for the arrow go down a font.
inline void flb_route(F1Frame &f, int x0, int x1, int y, const Route &r, F1Font font) {
  const int tall = f1_cell_h(font);
  while (font != F1Font::F8 && x1 - x0 - flb_w(r.from, font) - flb_w(r.to, font) < 6)
    font = (F1Font) ((uint8_t) font - 1);
  y += (tall - f1_cell_h(font)) / 2;
  flb_text(f, x0, y, r.from, kFlGold, font);
  flb_text(f, x1, y, r.to, kFlGold, font, F1Align::RIGHT);

  const bool big = font == F1Font::F32;
  const int a = x0 + flb_w(r.from, font), b = x1 - flb_w(r.to, font), mid = y + f1_cell_h(font) / 2;
  const int head = big ? 7 : 4, half = big ? 5 : 3, tip = b - (big ? 6 : b - a < 10 ? 2 : 4);
  for (int i = 0; i < head; i++) {
    const int k = i * half / (head - 1);
    f1_line(f, tip - i, mid - k, tip - i, mid + k, kFlWhite);
  }
  const int dot = big ? 1 : 0, step = big ? 5 : 3;
  for (int x = tip - head - step + 1; x >= a + 1; x -= step)
    f1_rect(f, x - dot, mid - dot, x, mid, kFlGrey);
}

// The city centered under its code, moved in to stay between lo and hi.
inline void flb_city_text(F1Frame &f, int cx, int y, const char *code, int lo, int hi) {
  const char *city = flb_city(code);
  const int w = flb_w(city, F1Font::F8);
  int x = cx - w / 2;
  x = x + w > hi ? hi - w : x < lo ? lo : x;
  flb_text(f, x, y, city, kFlGrey, F1Font::F8);
}

// What stands where the route would: the registration, unless the bar already
// says it, then the type, then the label. True for the registration, when the
// type still has a line of its own.
inline bool flb_no_route(const Plane &p, char *out, size_t n) {
  if (p.reg[0] && strcmp(p.reg, plane_label(p)) != 0) {
    snprintf(out, n, "%s", p.reg);
    return true;
  }
  plane_type_name(out, n, p.type, false);
  if (out[0] == '\0')
    snprintf(out, n, "%s", plane_label(p));
  return false;
}

// "1,875 ft" with the number in `font` and the unit small and grey beside it.
// Returns the x after it.
inline int flb_value(F1Frame &f, int x, int y, const char *v, F1Font font) {
  char num[16];
  const char *unit = strchr(v, ' ');
  snprintf(num, sizeof(num), "%.*s", (int) (unit != nullptr ? unit - v : strlen(v)), v);
  flb_text(f, x, y, num, kFlWhite, font);
  x += flb_w(num, font);
  if (unit == nullptr)
    return x;
  flb_text(f, x + 2, y + (font == F1Font::F8 ? 0 : 5), unit + 1, kFlGrey, F1Font::F8);
  return x + 2 + flb_w(unit + 1, F1Font::F8);
}

inline int flb_value_w(const char *v, F1Font font) {
  const char *unit = strchr(v, ' ');
  return unit == nullptr ? flb_w(v, font) : (int) (unit - v) * f1_cell_w(font) + 2 + flb_w(unit + 1, F1Font::F8);
}

// The altitude, and a triangle after it when the plane climbs or descends.
inline void flb_altitude(F1Frame &f, int x, int y, const char *alt, int dir, F1Font font) {
  x = flb_value(f, x, y, alt, font) + 2;
  const int h = font == F1Font::F8 ? 4 : 7, top = y + (font == F1Font::F8 ? 2 : 5);
  for (int k = 0; k < h && dir != 0; k++) {
    const int half = k * 3 / (h - 1), yy = dir > 0 ? top + k : top + h - 1 - k;
    f1_line(f, x + 3 - half, yy, x + 3 + half, yy, dir > 0 ? kFlGreen : kFlOrange);
  }
}

constexpr int kFlbJetW = 47, kFlbJetH = 15;

// An airliner from the side, nose right, its tail in the airline's color.
inline void flb_jet(F1Frame &f, int x, int y, uint32_t tail) {
  static const uint8_t kBody[][2] = {{0, 4},  {0, 5},  {1, 6},  {1, 8},  {1, 38},
                                     {1, 42}, {1, 45}, {1, 46}, {2, 44}, {5, 41}};
  for (int i = 0; i < 10; i++)
    f1_rect(f, x + kBody[i][0], y + i, x + kBody[i][1], y + i, i < 4 ? tail : 0xEBEBF0);
  f1_rect(f, x + 1, y + 4, x + 6, y + 4, tail);
  for (int i = 11; i <= 38; i += 3)
    f1_px(f, x + i, y + 6, 0x283C5A);
  f1_rect(f, x + 41, y + 6, x + 42, y + 6, 0x283C5A);
  f1_rect(f, x + 21, y + 10, x + 26, y + 11, 0x606060);
  for (int i = 0; i < 7; i++)
    f1_rect(f, x + 19 - i, y + 8 + i, x + 28 - i * 10 / 6, y + 8 + i, 0xA8A8B0);
}

// ---- The board -------------------------------------------------------------

// The lines every size shows, worded once.
struct FlbLines {
  char alt[24], speed[16], where[24], big[24];
  int dir;         // 1 climbing, -1 descending
  bool type_line;  // the type isn't the big line, so it has its own
  uint32_t where_rgb, tail;
};

inline FlbLines flb_lines(const FlScene &s, bool narrow) {
  const Plane &p = s.sky->p[s.card];
  FlbLines l{};
  alt_text(l.alt, sizeof(l.alt), p, s.metric);
  speed_text(l.speed, sizeof(l.speed), p.ground ? NAN : p.gs_kt, s.metric);
  l.dir = p.ground || p.alt_ft == kAltUnknown ? 0 : vrate_dir(p.vrate_fpm);
  const bool overhead = cpa_overhead(s.cpa);
  l.where_rgb = overhead ? kFlCyan : kFlWhite;
  if (overhead) {
    const unsigned secs = (unsigned) lroundf(s.cpa.secs);
    // At 12 letters a single panel is full
    snprintf(l.where, sizeof(l.where), !narrow ? "Overhead in %u s" : secs < 100 ? "Over in %u s" : "Over in %us",
             secs);
  } else {
    where_text(l.where, sizeof(l.where), p, s.metric);
  }
  l.type_line = s.route != nullptr || flb_no_route(p, l.big, sizeof(l.big));
  l.tail = f1_on_black(flb_paint(p.call).bar);
  return l;
}

// The type's full name for the two bigger screens, "" when the big line
// already says exactly that.
inline void flb_full_type(char *out, size_t n, const Plane &p, const FlbLines &l) {
  plane_type_name(out, n, p.type, true);
  if (strcmp(out, l.big) == 0)
    out[0] = '\0';
}

inline void flb_64(F1Frame &f, const FlScene &s) {
  const Plane &p = s.sky->p[s.card];
  const FlbLines l = flb_lines(s, true);
  flb_head(f, p, 10, 1, F1Font::F8);
  if (s.route != nullptr) {
    flb_route(f, 1, 63, 13, *s.route, F1Font::F16);
  } else {
    const F1Font big = flb_fit(l.big, 64, F1Font::F16);
    flb_text(f, 32, (l.type_line ? 21 : 25) - f1_cell_h(big) / 2, l.big, kFlGold, big, F1Align::CENTER);
  }
  if (l.type_line) {
    char type[24];
    flb_text(f, 32, 30, plane_type_name(type, sizeof(type), p.type, false), kFlGrey, F1Font::F8, F1Align::CENTER);
  }
  const int w = flb_value_w(l.alt, F1Font::F8) + (l.dir != 0 ? 9 : 0);
  flb_altitude(f, 32 - w / 2, 39, l.alt, l.dir, F1Font::F8);
  flb_value(f, 32 - flb_value_w(l.speed, F1Font::F8) / 2, 47, l.speed, F1Font::F8);
  flb_text(f, 32, 56, l.where, l.where_rgb, F1Font::F8, F1Align::CENTER);
}

inline void flb_128x64(F1Frame &f, const FlScene &s) {
  const Plane &p = s.sky->p[s.card];
  const FlbLines l = flb_lines(s, true);
  flb_head(f, p, 10, 1, F1Font::F8);
  if (s.route != nullptr) {
    flb_route(f, 2, 74, 14, *s.route, F1Font::F16);
  } else {
    const F1Font big = flb_fit(l.big, 74, F1Font::F16);
    flb_text(f, 2, 14 + (16 - f1_cell_h(big)) / 2, l.big, kFlGold, big);
  }
  flb_jet(f, 79, 15, l.tail);
  flb_altitude(f, 2, 33, l.alt, l.dir, F1Font::F16);
  flb_value(f, 126 - flb_value_w(l.speed, F1Font::F16), 33, l.speed, F1Font::F16);
  flb_text(f, 2, 51, l.where, l.where_rgb, F1Font::F12);
  if (l.type_line) {
    char type[24];
    flb_text(f, 126, 54, plane_type_name(type, sizeof(type), p.type, false), kFlGrey, F1Font::F8, F1Align::RIGHT);
  }
}

// The route on the left half, the plane and its numbers on the right.
inline void flb_256x64(F1Frame &f, const FlScene &s) {
  constexpr int kLeft = 2, kRight = 130, kJet = 134, kNum = 184;
  const Plane &p = s.sky->p[s.card];
  const FlbLines l = flb_lines(s, false);
  char type[24];
  flb_head(f, p, 12, 1, F1Font::F12);
  if (s.route != nullptr) {
    flb_route(f, kLeft, kRight, 15, *s.route, F1Font::F32);
    flb_city_text(f, kLeft + 24, 50, s.route->from, 1, kRight);
    flb_city_text(f, kRight - 24, 50, s.route->to, 1, kRight);
  } else {
    flb_full_type(type, sizeof(type), p, l);
    const F1Font big = flb_fit(l.big, kRight - kLeft, F1Font::F32);
    const int cx = (kLeft + kRight) / 2;
    flb_text(f, cx, (type[0] ? 31 : 39) - f1_cell_h(big) / 2, l.big, kFlGold, big, F1Align::CENTER);
    flb_text(f, cx, 50, type, kFlLight, F1Font::F12, F1Align::CENTER);
  }
  flb_jet(f, kJet, 17, l.tail);
  if (s.route != nullptr)
    flb_text(f, kJet + kFlbJetW / 2, 36, plane_type_name(type, sizeof(type), p.type, false), kFlGrey, F1Font::F8,
             F1Align::CENTER);
  flb_altitude(f, kNum, 15, l.alt, l.dir, F1Font::F16);
  flb_value(f, kNum, 32, l.speed, F1Font::F16);
  flb_text(f, kJet, 50, l.where, l.where_rgb, F1Font::F12);
}

// The two nearest planes besides the board's.
inline void flb_next(F1Frame &f, const FlScene &s, int y) {
  f1_line(f, 0, y, f.w - 1, y, kFlDim);
  flb_text(f, 2, y + 2, "NEXT", kFlGrey, F1Font::F8);
  for (uint8_t i = 0, rows = 0; i < s.sky->n && rows < 2; i++) {
    if (i == s.card)
      continue;
    const Plane &q = s.sky->p[i];
    const uint32_t rgb = rows == 0 ? kFlWhite : kFlLight;
    const int yy = y + 2 + 8 * rows++;
    char dist[16];
    flb_text(f, 29, yy, plane_label(q), q.emergency ? kFlRed : rgb, F1Font::F8);
    flb_text(f, 126, yy, dist_text(dist, sizeof(dist), q.dist_km, s.metric), rgb, F1Font::F8, F1Align::RIGHT);
  }
}

inline void flb_128x128(F1Frame &f, const FlScene &s) {
  const Plane &p = s.sky->p[s.card];
  const FlbLines l = flb_lines(s, false);
  // A plane alone has no NEXT lines: spread the rest over their room
  const bool next = s.sky->n > 1;
  const int gap = next ? 0 : 4;
  int y = 18 + gap;
  flb_head(f, p, 13, 2, F1Font::F12);
  if (s.route != nullptr) {
    flb_route(f, 17, 111, y, *s.route, F1Font::F16);
    flb_city_text(f, 29, y + 16, s.route->from, 1, 127);
    flb_city_text(f, 99, y + 16, s.route->to, 1, 127);
  } else {
    const F1Font big = flb_fit(l.big, 128, F1Font::F32);
    flb_text(f, 64, y + 13 - f1_cell_h(big) / 2, l.big, kFlGold, big, F1Align::CENTER);
  }
  y += 27 + gap;
  flb_jet(f, 64 - kFlbJetW / 2, y, l.tail);
  y += kFlbJetH + 1 + gap;
  char type[24];
  flb_full_type(type, sizeof(type), p, l);
  flb_text(f, 64, y, type, kFlLight, F1Font::F12, F1Align::CENTER);
  y += 14 + gap;
  flb_altitude(f, 4, y, l.alt, l.dir, F1Font::F16);
  flb_value(f, 124 - flb_value_w(l.speed, F1Font::F16), y, l.speed, F1Font::F16);
  y += 18 + gap;
  flb_text(f, 64, y, l.where, l.where_rgb, F1Font::F12, F1Align::CENTER);
  if (next)
    flb_next(f, s, 109);
}

// 192x64 (three modules in a row): the 128x64 board under the head bar that
// runs the whole width, and in the 64 pixels right of it the next two planes,
// nearest first, each its label over its distance, as the square's NEXT rows
// have them.
inline void flb_192x64(F1Frame &f, const FlScene &s) {
  flb_128x64(f, s);
  constexpr int kX = 132, kTop = 13;  // under the 10 + 1 + 1 rows of the head bar
  const int right = f.w - 2;
  f1_line(f, 129, kTop, 129, f.h - 1, kFlDim);
  flb_text(f, kX, kTop + 1, "NEXT", kFlGrey, F1Font::F8);
  uint8_t rows = 0;
  for (uint8_t i = 0; i < s.sky->n && rows < 2; i++) {
    if (i == s.card)
      continue;
    const Plane &q = s.sky->p[i];
    const uint32_t rgb = rows == 0 ? kFlWhite : kFlLight;
    const int y = kTop + 10 + 18 * rows++;
    char dist[16];
    flb_text(f, kX, y, plane_label(q), q.emergency ? kFlRed : rgb, F1Font::F8);
    flb_text(f, right, y + 8, dist_text(dist, sizeof(dist), q.dist_km, s.metric), kFlGrey, F1Font::F8,
             F1Align::RIGHT);
  }
  if (rows == 0)
    flb_text(f, kX, kTop + 10, "none", kFlGrey, F1Font::F8);
}

inline void fl_board(F1Frame &f, const FlScene &s) {
  fl_frame_clear(f);
  if (f.w >= 256)
    flb_256x64(f, s);
  else if (f.h >= 128)
    flb_128x128(f, s);
  else if (f.w >= 192)
    flb_192x64(f, s);
  else if (f.w >= 128)
    flb_128x64(f, s);
  else
    flb_64(f, s);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
