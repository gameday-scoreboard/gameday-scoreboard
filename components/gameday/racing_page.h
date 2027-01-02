// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the F1 page (firmware/pages/f1.yaml) draws: each scene as pixels on
// a canvas (the track, dots, blocks, flags) and up to kF1Texts lines of text
// on labels over it, in the panel's Spleen fonts. The component keeps the
// race (racing.h); this file only turns it into a frame, so the host tests
// draw every scene and tools/ can save them as pictures.
//
// The scenes: the track map (each car a team-colour dot around the circuit,
// placed from its gap and the leader's lap time, gliding between reads with
// a short trail; the leader outlined in gold, the followed driver in white;
// a car right on the car ahead stepped just off the line beside it), the
// gap ribbon (every car on one line, spaced by its gap),
// the battle cam (the closest pair in the top 10), your driver, and the
// moments (lights out, an overtake, the chequered flag and podium). Between
// sessions, when the next one is; with no scene to show, the running order.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "racing.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// strftime's %l and %e pad with a space: upper case, single spaces.
inline void f1_when_text(char *out, size_t n, const char *raw) {
  size_t o = 0;
  for (size_t i = 0; raw[i] != '\0' && o + 1 < n; i++) {
    const char c = raw[i] >= 'a' && raw[i] <= 'z' ? (char) (raw[i] - 'a' + 'A') : raw[i];
    if (c == ' ' && (o == 0 || out[o - 1] == ' '))
      continue;
    out[o++] = c;
  }
  out[o] = '\0';
}

// ---- The frame -------------------------------------------------------------

// F1's twelve rows on a bigger screen take 39, a board's twelve with their makes 50
constexpr uint8_t kF1Texts = kRacingBoards ? 52 : 40;
// Spleen 5x8, 6x12, 8x16 and 16x32: the page's spleen_8, _12, _16, _32.
enum class F1Font : uint8_t { F8, F12, F16, F32 };
inline int f1_cell_w(F1Font f) { return f == F1Font::F8 ? 5 : f == F1Font::F12 ? 6 : f == F1Font::F16 ? 8 : 16; }
inline int f1_cell_h(F1Font f) { return f == F1Font::F8 ? 8 : f == F1Font::F12 ? 12 : f == F1Font::F16 ? 16 : 32; }

struct F1Text {
  int16_t x{0}, y{0};  // the label's top left
  F1Font font{F1Font::F8};
  uint8_t space{0};  // pixels between letters (f1_letter_space)
  uint32_t rgb{0xFFFFFF};
  char s[26]{};
};

struct F1Frame {
  int w{128}, h{64};
  uint16_t *px{nullptr};  // RGB565, row by row, `stride` pixels a row
  int stride{0};          // 0: w; more when the canvas pads its rows or is wider than the picture
  F1Text t[kF1Texts]{};
  uint8_t nt{0};
  bool defer_caution{false};  // The border also goes around the tower beside the scene.
};

// A bigger screen than one or two modules: two rows of two, or four in a row.
inline bool f1_big(const F1Frame &f) { return f.w >= 256 || f.h >= 128; }

constexpr uint16_t f1_565(uint32_t rgb) {
  return (uint16_t) (((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

// A colour at a fraction of its brightness, in 256ths.
inline uint32_t f1_dim(uint32_t rgb, uint32_t k) {
  return (((rgb >> 16 & 0xFF) * k >> 8) << 16) | (((rgb >> 8 & 0xFF) * k >> 8) << 8) | ((rgb & 0xFF) * k >> 8);
}

// Black or white, whichever reads on a team colour.
inline uint32_t f1_ink(uint32_t bg) {
  const uint32_t y = (299 * (bg >> 16 & 0xFF) + 587 * (bg >> 8 & 0xFF) + 114 * (bg & 0xFF)) / 1000;
  return y > 140 ? 0x000000 : 0xFFFFFF;
}

// A team colour as text on black: a dark one (Red Bull's navy, Williams's)
// would vanish on the LEDs, so it lifts toward white.
inline uint32_t f1_on_black(uint32_t rgb) {
  const uint32_t r = rgb >> 16 & 0xFF, g = rgb >> 8 & 0xFF, b = rgb & 0xFF;
  const uint32_t m = r > g ? (r > b ? r : b) : (g > b ? g : b);
  if (m >= 120)
    return rgb;
  auto up = [](uint32_t c) { return c + (255 - c) / 2; };
  return (up(r) << 16) | (up(g) << 8) | up(b);
}

constexpr uint32_t kF1White = 0xFFFFFF, kF1Grey = 0x8C8C8C, kF1Dim = 0x3C3C3C, kF1TrackRgb = 0x464646;
constexpr uint32_t kF1Green = 0x00D23C, kF1Red = 0xEB1919, kF1Orange = 0xFF7800, kF1Yellow = 0xFFC800,
                   kF1Purple = 0x9628E6, kF1Gold = 0xFFB000;

inline void f1_px(F1Frame &f, int x, int y, uint32_t rgb) {
  if (f.px != nullptr && x >= 0 && y >= 0 && x < f.w && y < f.h)
    f.px[y * (f.stride > 0 ? f.stride : f.w) + x] = f1_565(rgb);
}

inline void f1_rect(F1Frame &f, int x0, int y0, int x1, int y1, uint32_t rgb) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      f1_px(f, x, y, rgb);
}

inline void f1_box(F1Frame &f, int x0, int y0, int x1, int y1, uint32_t rgb) {
  for (int x = x0; x <= x1; x++) {
    f1_px(f, x, y0, rgb);
    f1_px(f, x, y1, rgb);
  }
  for (int y = y0; y <= y1; y++) {
    f1_px(f, x0, y, rgb);
    f1_px(f, x1, y, rgb);
  }
}

// Each pixel of a line, for `fn(x, y)`, until it returns false. Returns
// false when it stopped early.
template<typename F> inline bool f1_walk(int x0, int y0, int x1, int y1, F &&fn) {
  const int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
  const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (int k = 0; k < 400; k++) {
    if (!fn(x0, y0))
      return false;
    if (x0 == x1 && y0 == y1)
      break;
    const int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y0 += sy;
    }
  }
  return true;
}

inline void f1_line(F1Frame &f, int x0, int y0, int x1, int y1, uint32_t rgb) {
  f1_walk(x0, y0, x1, y1, [&](int x, int y) {
    f1_px(f, x, y, rgb);
    return true;
  });
}

// A filled circle, or its ring when `ring`.
inline void f1_disc(F1Frame &f, int cx, int cy, int r, uint32_t rgb, bool ring = false) {
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++) {
      const int d = x * x + y * y;
      if (d <= r * r + r && (!ring || d >= (r - 1) * (r - 1) + (r - 1)))
        f1_px(f, cx + x, cy + y, rgb);
    }
}

enum class F1Align : uint8_t { LEFT, CENTER, RIGHT };

// Spleen 5x8's "+" fills its whole cell, so it runs into the digit after it
// and "+4.588" reads as one glyph. A 5x8 line with a signed number gets a
// pixel between its letters ("-" too, so a gap ahead and a gap behind line
// up); every other line keeps the font's own spacing.
inline uint8_t f1_letter_space(const char *s, F1Font font) {
  if (font != F1Font::F8)
    return 0;
  for (const char *p = s; p[0] != '\0'; p++)
    if ((p[0] == '+' || p[0] == '-') && p[1] >= '0' && p[1] <= '9')
      return 1;
  return 0;
}

// As LVGL measures a label: the cells, and the spacing between letters.
inline int f1_text_w(const char *s, F1Font font) {
  int n = 0;  // letters, not bytes: "°" is two in UTF-8
  for (const char *c = s; *c; c++)
    n += ((uint8_t) *c & 0xC0) != 0x80;
  return n * f1_cell_w(font) + (n > 1 ? (n - 1) * f1_letter_space(s, font) : 0);
}

// A line of text at x (its left, centre or right edge) and y (its top).
inline void f1_text(F1Frame &f, int x, int y, const char *s, uint32_t rgb, F1Font font = F1Font::F8,
                    F1Align a = F1Align::LEFT) {
  if (f.nt >= kF1Texts || s == nullptr || s[0] == '\0')
    return;
  F1Text &t = f.t[f.nt++];
  snprintf(t.s, sizeof(t.s), "%s", s);
  const int w = f1_text_w(t.s, font);
  t.x = (int16_t) (a == F1Align::LEFT ? x : a == F1Align::CENTER ? x - w / 2 : x - w);
  t.y = (int16_t) y;
  t.font = font;
  t.space = f1_letter_space(t.s, font);
  t.rgb = rgb;
}

// ---- Words -----------------------------------------------------------------

// A gap in seconds, from ms, in at most `width` characters: "0.84", "12.4",
// "103". "" for none.
inline void f1_gap_text(char *out, size_t n, int32_t ms, int width = 5) {
  if (ms < 0) {
    out[0] = '\0';
    return;
  }
  const double s = ms / 1000.0;
  for (int d = 3; d >= 0; d--) {
    char t[16];
    snprintf(t, sizeof(t), "%.*f", d, s);
    if ((int) strlen(t) <= width || d == 0) {
      snprintf(out, n, "%s", t);
      return;
    }
  }
}

// The header's word: "L34" in a race that runs, "GRID" before it, "FINISH"
// after; the session's name in practice and qualifying.
inline void f1_lap_text(char *out, size_t n, const F1Race &r, const char *session) {
  if (!f1_racing(r.kind))
    snprintf(out, n, "%s", session);
  else if (r.state == F1State::PRE || r.lap == 0)
    snprintf(out, n, "GRID");
  else if (r.state == F1State::POST || r.flag == F1Flag::CHECKER)
    snprintf(out, n, "FINISH");
  else
    snprintf(out, n, "L%u", (unsigned) r.lap);
}

// The flag after the header's word; returns the x after it.
inline int f1_flag_box(F1Frame &f, int x, int y, F1Flag flag) {
  switch (flag) {
    case F1Flag::SC:
    case F1Flag::VSC:
    case F1Flag::YELLOW: {
      const char *w = flag == F1Flag::SC ? "SC" : flag == F1Flag::VSC ? "VSC" : "YEL";
      const int bw = f1_text_w(w, F1Font::F8) + 2;
      f1_rect(f, x, y, x + bw - 1, y + 7, kF1Yellow);
      f1_text(f, x + 1, y, w, 0x000000);
      return x + bw + 2;
    }
    case F1Flag::RED:
      f1_rect(f, x, y, x + 9, y + 7, kF1Red);
      return x + 12;
    case F1Flag::CHECKER:
      for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
          if ((i + j) % 2 == 0)
            f1_rect(f, x + i * 2, y + j * 2, x + i * 2 + 1, y + j * 2 + 1, kF1White);
      return x + 10;
    case F1Flag::GREEN:
      f1_rect(f, x, y + 1, x + 5, y + 6, kF1Green);
      return x + 8;
    default:
      return x;
  }
}

// "IN 2D 14H", "IN 3H 05M", "IN 12M", "SOON"
inline void f1_countdown(char *out, size_t n, int64_t secs) {
  if (secs <= 60) {
    snprintf(out, n, "SOON");
    return;
  }
  const long d = (long) (secs / 86400), h = (long) (secs % 86400 / 3600), m = (long) (secs % 3600 / 60);
  if (d > 0)
    snprintf(out, n, "IN %ldD %ldH", d, h);
  else if (h > 0)
    snprintf(out, n, "IN %ldH %02ldM", h, m);
  else
    snprintf(out, n, "IN %ldM", m);
}

// ---- The track -------------------------------------------------------------

// A circuit's outline: a closed loop of points in a 256 by 256 box, the
// start and finish line at point 0, in the direction the cars run.
struct F1Outline {
  const uint8_t (*pt)[2]{nullptr};
  uint8_t n{0};
};

// One shape for every Grand Prix until the real circuits are in: a lap
// with a hairpin, a long straight and an esse.
inline F1Outline f1_generic_outline() {
  static const uint8_t kPts[][2] = {
      {128, 236}, {40, 236},  {16, 220}, {12, 190}, {28, 168}, {60, 160}, {78, 140}, {70, 112},
      {40, 96},   {22, 70},   {24, 40},  {48, 18},  {88, 14},  {120, 30}, {136, 58}, {160, 70},
      {196, 54},  {224, 30},  {244, 44}, {244, 100}, {226, 130}, {200, 150}, {206, 180}, {236, 200},
      {236, 226}, {214, 236},
  };
  F1Outline o;
  o.pt = kPts;
  o.n = (uint8_t) (sizeof(kPts) / sizeof(kPts[0]));
  return o;
}

constexpr uint8_t kF1TrackPts = 160;

// The outline fitted into a box on the panel, with the distance along it
// at each point, worked out once for a box and outline.
struct F1TrackFit {
  const void *src{nullptr};
  int bx{0}, by{0}, bw{0}, bh{0};
  float x[kF1TrackPts + 1]{}, y[kF1TrackPts + 1]{}, cum[kF1TrackPts + 1]{};
  int16_t rx[kF1TrackPts + 1]{}, ry[kF1TrackPts + 1]{};  // each point on its pixel
  uint8_t n{0};  // points, the first repeated at the end
  float len{0};
  // The loop turns from +x toward +y (clockwise on the panel, where y runs
  // down), so its inside is a quarter turn that way from the way cars run
  bool ccw{false};

  void fit(const F1Outline &o, int x0, int y0, int w, int h) {
    if (src == (const void *) o.pt && bx == x0 && by == y0 && bw == w && bh == h)
      return;
    src = o.pt;
    bx = x0;
    by = y0;
    bw = w;
    bh = h;
    n = 0;
    if (o.pt == nullptr || o.n < 3)
      return;
    int minx = 255, maxx = 0, miny = 255, maxy = 0;
    const uint8_t m = o.n > kF1TrackPts ? kF1TrackPts : o.n;
    for (uint8_t i = 0; i < m; i++) {
      minx = o.pt[i][0] < minx ? o.pt[i][0] : minx;
      maxx = o.pt[i][0] > maxx ? o.pt[i][0] : maxx;
      miny = o.pt[i][1] < miny ? o.pt[i][1] : miny;
      maxy = o.pt[i][1] > maxy ? o.pt[i][1] : maxy;
    }
    const float sx = (w - 1) / (float) (maxx - minx > 0 ? maxx - minx : 1);
    const float sy = (h - 1) / (float) (maxy - miny > 0 ? maxy - miny : 1);
    const float s = sx < sy ? sx : sy;
    const float ox = x0 + ((w - 1) - (maxx - minx) * s) / 2, oy = y0 + ((h - 1) - (maxy - miny) * s) / 2;
    for (uint8_t i = 0; i <= m; i++) {
      const uint8_t k = i == m ? 0 : i;
      x[i] = ox + (o.pt[k][0] - minx) * s;
      y[i] = oy + (o.pt[k][1] - miny) * s;
      cum[i] = i == 0 ? 0 : cum[i - 1] + std::sqrt((x[i] - x[i - 1]) * (x[i] - x[i - 1]) + (y[i] - y[i - 1]) * (y[i] - y[i - 1]));
      rx[i] = (int16_t) std::lround(x[i]);
      ry[i] = (int16_t) std::lround(y[i]);
    }
    n = (uint8_t) (m + 1);
    len = cum[m];
    float area = 0;
    for (uint8_t i = 1; i < n; i++)
      area += x[i - 1] * y[i] - x[i] * y[i - 1];
    ccw = area > 0;
  }

  // Where a fraction of the lap is on the panel, unrounded.
  void atf(float frac, float &px, float &py) const {
    if (n < 2 || len <= 0) {
      px = (float) bx;
      py = (float) by;
      return;
    }
    frac -= std::floor(frac);
    const float d = frac * len;
    uint8_t i = 1;
    while (i < n - 1 && cum[i] < d)
      i++;
    const float seg = cum[i] - cum[i - 1] > 0 ? cum[i] - cum[i - 1] : 1;
    const float u = (d - cum[i - 1]) / seg;
    px = x[i - 1] + (x[i] - x[i - 1]) * u;
    py = y[i - 1] + (y[i] - y[i - 1]) * u;
  }

  // Where a fraction of the lap is on the panel.
  void at(float frac, int &px, int &py) const {
    float fx, fy;
    atf(frac, fx, fy);
    px = (int) std::lround(fx);
    py = (int) std::lround(fy);
  }

  // No pixel of the drawn circuit within `r` pixels of (px, py), across or
  // down, but the stretch `own` pixels either side of `at` (a fraction of
  // the lap): a 3 by 3 dot there wouldn't touch another stretch.
  bool clear(int px, int py, int r, float at, float own) const {
    at = (at - std::floor(at)) * len;
    for (uint8_t i = 1; i < n; i++) {
      const int x0 = rx[i - 1], y0 = ry[i - 1], x1 = rx[i], y1 = ry[i];
      if (px + r < (x0 < x1 ? x0 : x1) || px - r > (x0 > x1 ? x0 : x1) || py + r < (y0 < y1 ? y0 : y1) ||
          py - r > (y0 > y1 ? y0 : y1))
        continue;
      const int ax = x1 > x0 ? x1 - x0 : x0 - x1, ay = y1 > y0 ? y1 - y0 : y0 - y1;
      const float per = (cum[i] - cum[i - 1]) / (float) (ax > ay ? (ax > 0 ? ax : 1) : ay);  // along the lap a pixel
      int k = 0;
      if (!f1_walk(x0, y0, x1, y1, [&](int lx, int ly) {
            float d = std::fabs(cum[i - 1] + per * (float) k++ - at);
            d = d < len - d ? d : len - d;
            return d <= own || !(lx >= px - r && lx <= px + r && ly >= py - r && ly <= py + r);
          }))
        return false;
    }
    return true;
  }
};

// ---- What the page keeps between frames ------------------------------------

constexpr uint8_t kF1Trail = 4;

struct F1Glide {
  uint32_t id{0};
  float frac{-1};  // where the dot is drawn, -1 before the first frame
  int16_t tx[kF1Trail]{}, ty[kF1Trail]{};
  uint8_t nt{0};
  // Beside the car ahead: 0 on the racing line, 1 off it to the outside of
  // the circuit, -1 to the inside. Kept until the two are clear apart.
  int8_t side{0};
  int8_t dx{0}, dy{0};  // this frame's step off the line; 0, 0 when no spot was clear
  uint8_t wait{0};      // frames before it may step off again, after a step
};

// A car on the racing line under kF1SplitPx from the car ahead (across or
// down) steps kF1StepPx off the line, so the two are two dots, not one. It
// goes back once they are more than kF1RejoinPx apart, so a car at the edge
// doesn't hop each frame. A spot within kF1GuardPx of another stretch of
// the circuit, off the map, or on a car ahead isn't taken: the car stays on
// the line, and once back on it waits kF1WaitFrames before stepping off again.
constexpr int kF1SplitPx = 3, kF1RejoinPx = 5, kF1StepPx = 3, kF1GuardPx = 2;
// The car's own stretch, either side along the lap, which the guard skips:
// the step is measured from it.
constexpr float kF1OwnPx = 4;
constexpr uint8_t kF1WaitFrames = 10;  // two seconds at the page's five frames a second

struct F1PageState {
  F1Glide car[kF1Cars]{};
  F1TrackFit fit{};
  uint32_t frame{0};
  // Fly the track's camera: the car it is about, whether it has dropped
  // behind the car chasing that one, and how far back along the lap it sits
  uint32_t fly_id{0};
  bool fly_chase{false};
  float fly_off{0};
  uint32_t fly_ms{0};  // when it last drew, 0 before it has
  // Your driver: the place last drawn, and a gain or loss to flash
  uint32_t drv_id{0};
  uint8_t drv_pos{0};
  int8_t drv_delta{0};
  uint32_t drv_flash_ms{0};
  // The battle cam's pair when picked, and its gap and lap then, for the trend
  uint32_t bat_a{0}, bat_b{0};
  int32_t bat_gap0{-1};
  uint16_t bat_lap0{0};
  // The big track's line (racing_big.h): the car ahead and the driver it is
  // about, their gap when this lap began, and whether the last one closed it
  uint32_t line_a{0}, line_b{0};
  int32_t line_gap{0};
  uint16_t line_lap{0};
  bool line_closing{false};
  // Its map: the corner of the dot each code is at, the followed driver's and
  // the leader's
  uint8_t tag[2]{};
  // The look up on a bigger screen (racing_big.h), and since when; 0 before
  // the first
  uint8_t look{0};
  uint32_t look_ms{0};
};

// f1_begin, and the dots with it: the same drivers come back in the next
// session, and theirs would start from where the last one left them.
inline void f1_begin(F1Race &r, F1PageState &ps, RacingId comp, F1Kind kind) {
  if (r.comp != comp) {
    for (F1Glide &g : ps.car)
      g = F1Glide{};
  }
  f1_begin(r, comp, kind);
}

// The page select moved to or from F1 because the panel did it (the boot's
// restore), not somebody's pick: pages/f1.yaml's callback skips it.
// sin(a) to within 0.06, from two parabolas: enough for a 3 pixel wave, and
// the double sin it stands in for links about 3.5 KB of libm.
inline float f1_wave(float a) {
  constexpr float kPi = 3.14159265f;
  a -= 2 * kPi * std::floor(a / (2 * kPi));
  const float sign = a > kPi ? -1.0f : 1.0f;
  if (a > kPi)
    a -= kPi;
  return sign * 4 * a * (kPi - a) / (kPi * kPi);
}

struct F1Flags {
  bool own_change{false};
};
inline F1Flags &f1_flags() {
  static F1Flags f;
  return f;
}

// ---- What the page is told -------------------------------------------------

enum class F1Screen : uint8_t { SCENE, MOMENT, ORDER, NEXT, MESSAGE };

struct F1PageIn {
  F1Race *race{nullptr};  // not const: the battle cam keeps its pair in it
  const F1Weekend *weekend{nullptr};
  const F1Director *dir{nullptr};
  F1Outline outline{};
  int follow{-1};          // the followed driver's index in race->car
  uint8_t look{0};         // the owner's f1look on a bigger screen (racing_settings.h)
  uint32_t now_ms{0};
  bool live{false};        // a session is being followed and its reads are fresh
  const char *session{""};  // f1_session_word of the session followed
  // Between sessions: the next session's words, already in the owner's time
  const char *next_title{""};  // "ABU DHABI GRAND PRIX"
  const char *next_what{""};   // "QUALIFYING"
  const char *next_when{""};   // "SAT 2:00 PM", "SUN DEC 6"
  int64_t next_in_s{-1};       // seconds to go, -1 unknown
  // A message instead of everything: "Waiting for timing", "No race data right now" (no source named on screen)
  const char *msg_title{""};
  const char *msg_sub{""};
};

// ---- Scenes ----------------------------------------------------------------

namespace detail {

inline void f1_caution(F1Frame &f, const F1Race &r) {
  if (!f.defer_caution && (r.flag == F1Flag::SC || r.flag == F1Flag::VSC))
    f1_box(f, 0, 0, f.w - 1, f.h - 1, kF1Yellow);
}

// The track map's estimate of where each car is: the leader's fraction of
// its lap from the time since its lap began, each car behind by its gap
// over the leader's lap time. A car without a gap goes a second behind the
// car ahead; a lapped car by its laps down.
inline float f1_target(const F1Race &r, uint8_t i, float lead, float &behind_s) {
  const float lap_s = r.lap_len_ms / 1000.0f;
  const int32_t g = f1_gap(r, i);
  if (i == 0)
    behind_s = 0;
  else if (g >= 0)
    behind_s = g / 1000.0f;
  else
    behind_s += 1.0f;
  if (r.state == F1State::PRE || r.lap == 0)
    return -0.004f * i - 0.006f;  // two by two behind the line
  return lead - behind_s / lap_s;
}

// Puts the glides in running order before any is reset for a new car. A
// newcomer can take the old spot of a car still needed further back.
inline void f1_glides_sort(const F1Race &r, F1PageState &ps) {
  for (uint8_t i = 0; i < r.n; i++) {
    if (ps.car[i].id == r.car[i].id)
      continue;
    for (F1Glide &g : ps.car) {
      if (g.id == r.car[i].id) {
        std::swap(ps.car[i], g);
        break;
      }
    }
  }
  for (uint8_t i = r.n; i < kF1Cars && ps.car[i].id != 0; i++)
    ps.car[i] = F1Glide{};
}

// How far round the lap the leader is, 0 to 1, from the lap's start and its
// length. ESPN's lap number can be tens of seconds late; until it comes the
// estimate holds just short of the line, or with `ease` runs at full speed
// to 97% of the lap and then slows into the line without ever stopping, for
// a scene where a car that stops is the whole picture.
inline float f1_lead(const F1Race &r, uint32_t now_ms, bool ease = false) {
  if (r.state != F1State::IN || r.lap_ms == 0 || r.lap_len_ms == 0)
    return 0;
  const float u = (float) (now_ms - r.lap_ms) / (float) r.lap_len_ms;
  if (u < 0)
    return 0;
  if (!ease)
    return u > 0.985f ? 0.985f : u;
  // past 97%: the same speed where the two meet, then always slower, toward 99.9%
  const float x = u - 0.97f, room = 0.029f;
  return x <= 0 ? u : 0.97f + room * x / (x + room);
}

// Moves a car's glide toward a new read's spot, `rate` of the way a frame:
// over a few frames, not in one jump, the short way round the lap. A car not
// drawn yet, or more than a quarter lap off, goes straight there.
inline void f1_glide_to(F1Glide &g, float target, float rate) {
  float d = target - g.frac;
  d -= std::floor(d + 0.5f);
  if (g.frac < 0 || std::fabs(d) > 0.25f)
    g.frac = target;
  else
    g.frac += d * rate;
  g.frac -= std::floor(g.frac);  // back over the start line it would go under 0, which means not drawn yet
}

// How far apart two spots are: the larger of across and down.
inline int f1_apart(int x0, int y0, int x1, int y1) {
  const int dx = x0 > x1 ? x0 - x1 : x1 - x0, dy = y0 > y1 ? y0 - y1 : y1 - y0;
  return dx > dy ? dx : dy;
}

// Steps a car that is beside the car ahead off the racing line at (x, y):
// to its own side first, else the other, onto a spot inside the map's box,
// clear of the circuit and not on the dot of any of the `m` cars ahead,
// drawn at (ax[k], ay[k]). With neither spot clear, dx and dy stay 0 and
// the car is drawn on the line.
inline void f1_beside(const F1TrackFit &fit, F1Glide &g, int x, int y, const int *ax, const int *ay, int m) {
  g.dx = g.dy = 0;
  if (fit.len <= 0)
    return;
  float x0, y0, x1, y1;
  fit.atf(g.frac - 2 / fit.len, x0, y0);
  fit.atf(g.frac + 2 / fit.len, x1, y1);
  // Toward the inside of the loop: a quarter turn from the way the cars run
  float nx = y0 - y1, ny = x1 - x0;
  if (!fit.ccw) {
    nx = -nx;
    ny = -ny;
  }
  const float big = std::fabs(nx) > std::fabs(ny) ? std::fabs(nx) : std::fabs(ny);
  if (big < 0.01f)
    return;
  nx /= big;  // a pixel across or down at the longer of the two
  ny /= big;
  for (int k = 0; k < 2; k++) {
    const int s = k == 0 ? g.side : -g.side;  // 1 the outside, -1 the inside
    const int mx = x + (int) std::lround(-s * kF1StepPx * nx), my = y + (int) std::lround(-s * kF1StepPx * ny);
    // a pixel inside the box, so an outlined car's outline stays on the panel
    if (mx <= fit.bx || my <= fit.by || mx >= fit.bx + fit.bw - 2 || my >= fit.by + fit.bh - 2)
      continue;
    bool on_car = false;
    for (int j = 0; j < m && !on_car; j++)
      on_car = f1_apart(mx, my, ax[j], ay[j]) < kF1SplitPx;
    if (on_car || !fit.clear(mx, my, kF1GuardPx, g.frac, kF1OwnPx))
      continue;
    g.side = (int8_t) s;
    g.dx = (int8_t) (mx - x);
    g.dy = (int8_t) (my - y);
    return;
  }
}

// Where the two cars the text names were drawn; on is false for one that
// isn't on the map (nobody followed, or out).
struct F1Named {
  bool on{false};
  int16_t x{0}, y{0};
};

// The circuit where ps.fit has it, and every car on it. `thick` draws the
// line two pixels wide. `named` gets the followed driver, then the leader
// (one who is both is the leader).
inline void f1_track_map(F1Frame &f, const F1PageIn &in, F1PageState &ps, bool thick, F1Named (&named)[2]) {
  const F1Race &r = *in.race;
  // The circuit
  for (uint8_t i = 1; i < ps.fit.n; i++) {
    const int x0 = ps.fit.rx[i - 1], y0 = ps.fit.ry[i - 1], x1 = ps.fit.rx[i], y1 = ps.fit.ry[i];
    f1_line(f, x0, y0, x1, y1, kF1TrackRgb);
    if (thick) {
      const bool flat = std::abs(x1 - x0) > std::abs(y1 - y0);  // the second pixel under it, else beside it
      f1_line(f, x0 + !flat, y0 + flat, x1 + !flat, y1 + flat, kF1TrackRgb);
    }
  }
  int sx, sy;
  ps.fit.at(0, sx, sy);
  if (f1_big(f))
    f1_rect(f, sx - 1, sy - 2, sx, sy + 2, kF1White);
  else
    f1_px(f, sx, sy, kF1Grey);
  // The leader's place on its lap
  const float lead = f1_lead(r, in.now_ms);
  f1_glides_sort(r, ps);
  float behind = 0;
  const bool step = ps.frame % 2 == 0;
  int lx[kF1Cars], ly[kF1Cars];  // each car's spot on the racing line
  for (uint8_t i = 0; i < r.n; i++) {
    const float target = f1_target(r, i, lead, behind);
    const F1Car &c = r.car[i];
    F1Glide &g = ps.car[i];
    if (g.id != c.id) {
      g = F1Glide{};
      g.id = c.id;
    }
    if (c.out)
      continue;
    f1_glide_to(g, target, 0.35f);
    ps.fit.at(g.frac, lx[i], ly[i]);
  }
  // Side by side: from the front, a car on top of the car ahead steps off
  // the line (to the other side from the car ahead when that one stepped
  // off too, so three in a row are three dots), only while racing
  const bool split = f1_racing(r.kind) && r.state == F1State::IN;
  int ahead = -1;
  int dot_x[kF1Cars], dot_y[kF1Cars], nd = 0;  // the dots placed so far, ahead of this car
  for (uint8_t i = 0; i < r.n; i++) {
    F1Glide &g = ps.car[i];
    if (r.car[i].out)
      continue;
    const bool was_off = g.dx != 0 || g.dy != 0;
    const int8_t was_side = g.side;
    g.dx = g.dy = 0;
    if (!split || ahead < 0) {
      g.side = 0;
      g.wait = 0;
      dot_x[nd] = lx[i];
      dot_y[nd++] = ly[i];
      ahead = i;
      continue;
    }
    const F1Glide &a = ps.car[ahead];
    const int apart = f1_apart(lx[i], ly[i], lx[ahead], ly[ahead]);
    if (g.side == 0 && apart < kF1SplitPx)
      g.side = (int8_t) (a.dx != 0 || a.dy != 0 ? -a.side : 1);
    else if (g.side != 0 && apart > kF1RejoinPx)
      g.side = 0;
    // Off the line it stays put while its spot is clear; back on the line
    // after a step, it waits a moment before stepping off again
    if (g.side != 0 && (was_off || g.wait == 0))
      f1_beside(ps.fit, g, lx[i], ly[i], dot_x, dot_y, nd);
    const bool off = g.dx != 0 || g.dy != 0;
    if (off != was_off || (off && g.side != was_side))
      g.wait = kF1WaitFrames;
    else if (g.wait > 0)
      g.wait--;
    dot_x[nd] = lx[i] + g.dx;
    dot_y[nd++] = ly[i] + g.dy;
    ahead = i;
  }
  // Backmarkers first, so the leader is drawn on top. The cars the text
  // names (the leader, the followed driver) wait until the rest are down,
  // so no other dot covers their outline.
  int named_i[2] = {-1, -1};
  // The trail: the last few places, fading. On a bigger screen every trail is
  // down before the first dot, so a car's trail doesn't cross the car behind
  auto trail = [&](int i) {
    const F1Glide &g = ps.car[i];
    for (uint8_t k = 0; k < g.nt; k++)
      f1_px(f, g.tx[k], g.ty[k], f1_dim(r.car[i].rgb, 110 - 25 * k));
  };
  const bool trails_first = f1_big(f);
  for (int i = (int) r.n - 1; trails_first && i >= 0; i--)
    if (!r.car[i].out)
      trail(i);
  for (int i = (int) r.n - 1; i >= 0; i--) {
    const F1Car &c = r.car[i];
    F1Glide &g = ps.car[i];
    if (c.out)
      continue;
    const int x = lx[i] + g.dx, y = ly[i] + g.dy;
    if (!trails_first)
      trail(i);
    if (step && (g.nt == 0 || g.tx[0] != x || g.ty[0] != y)) {
      memmove(g.tx + 1, g.tx, sizeof(g.tx[0]) * (kF1Trail - 1));
      memmove(g.ty + 1, g.ty, sizeof(g.ty[0]) * (kF1Trail - 1));
      g.tx[0] = (int16_t) x;
      g.ty[0] = (int16_t) y;
      if (g.nt < kF1Trail)
        g.nt++;
    }
    const int k = i == 0 ? 1 : (i == in.follow ? 0 : -1);
    if (k >= 0) {
      named_i[k] = i;
      named[k].on = true;
      named[k].x = (int16_t) x;
      named[k].y = (int16_t) y;
      continue;
    }
    f1_rect(f, x - 1, y - 1, x + 1, y + 1, c.rgb);
  }
  // The named cars, outlined so a teammate in the same colour beside one
  // reads apart: the followed driver in the gap ribbon's white, the leader
  // in gold, so the two outlines don't need the text to tell them apart
  for (int k = 0; k < 2; k++) {
    if (named_i[k] < 0)
      continue;
    const int x = named[k].x, y = named[k].y;
    f1_box(f, x - 2, y - 2, x + 2, y + 2, k == 1 ? kF1Gold : kF1White);
    f1_rect(f, x - 1, y - 1, x + 1, y + 1, r.car[named_i[k]].rgb);
  }
}

inline void f1_track_scene(F1Frame &f, const F1PageIn &in, F1PageState &ps) {
  const F1Race &r = *in.race;
  const bool wide = f.w >= 128;
  char t[24];
  if (wide)
    ps.fit.fit(in.outline, 1, 1, 62, 62);
  else
    ps.fit.fit(in.outline, 1, 10, 62, 53);
  F1Named named[2];
  f1_track_map(f, in, ps, false, named);
  f1_lap_text(t, sizeof(t), r, in.session);
  if (wide) {
    const int x0 = 68;
    f1_text(f, x0, 0, t, kF1White);
    f1_flag_box(f, x0 + f1_text_w(t, F1Font::F8) + 2, 0, r.flag);
    if (r.n > 0) {
      f1_rect(f, x0, 12, x0 + 1, 23, r.car[0].rgb);
      f1_text(f, x0 + 4, 12, r.car[0].code, kF1White, F1Font::F12);
      f1_text(f, f.w, 14, "LEADS", kF1Grey, F1Font::F8, F1Align::RIGHT);
    }
    if (in.follow > 0) {
      const F1Car &c = r.car[in.follow];
      f1_rect(f, x0, 28, x0 + 1, 39, c.rgb);
      f1_text(f, x0 + 4, 28, c.code, kF1White, F1Font::F12);
      snprintf(t, sizeof(t), "P%u", (unsigned) (in.follow + 1));
      f1_text(f, f.w, 28, c.out ? "OUT" : t, kF1White, F1Font::F12, F1Align::RIGHT);
      const int32_t gap = f1_gap(r, (uint8_t) in.follow);
      const uint8_t down = f1_laps_down(r, (uint8_t) in.follow);
      char g[12];
      f1_gap_text(g, sizeof(g), gap);
      if (gap >= 0)
        snprintf(t, sizeof(t), "+%s", g);
      else if (down > 0)
        snprintf(t, sizeof(t), "+%uL", (unsigned) down);
      else
        t[0] = '\0';
      f1_text(f, x0 + 4, 42, t, kF1Grey);
    }
    f1_text(f, x0, 56, "EST", kF1Dim);
  } else {
    f1_text(f, 0, 0, t, kF1White);
    f1_flag_box(f, f1_text_w(t, F1Font::F8) + 2, 0, r.flag);
    if (r.n > 0)
      f1_text(f, f.w, 0, r.car[0].code, f1_on_black(r.car[0].rgb), F1Font::F8, F1Align::RIGHT);
  }
  f1_caution(f, r);
}

// The gap ribbon's scale in seconds: the furthest gap on the lead lap,
// rounded up. nogap counts the cars still racing that have no gap to show.
inline int f1_gap_span(const F1Race &r, uint8_t &nogap) {
  int32_t far = 0;
  nogap = 0;
  for (uint8_t i = 1; i < r.n; i++) {
    const int32_t g = f1_gap(r, i);
    if (g > far)
      far = g;
    if (g < 0 && !r.car[i].out && f1_laps_down(r, i) == 0)
      nogap++;
  }
  static const int kSpans[] = {10, 20, 30, 45, 60, 90, 120, 150};
  for (int s : kSpans)
    if (s * 1000 >= far)
      return s;
  return 150;
}

inline void f1_ribbon_scene(F1Frame &f, const F1PageIn &in, F1PageState &ps) {
  const F1Race &r = *in.race;
  const bool wide = f.w >= 128;
  char t[24];
  f1_lap_text(t, sizeof(t), r, in.session);
  f1_text(f, 0, 0, t, kF1White);
  const int fx = f1_flag_box(f, f1_text_w(t, F1Font::F8) + 3, 0, r.flag);
  if (wide)
    f1_text(f, fx + 1, 0, "GAP", kF1Grey);
  uint8_t nogap = 0;
  const int span = f1_gap_span(r, nogap);
  const int x0 = wide ? 4 : 2, x1 = wide ? 123 : 61, base = 40;
  f1_line(f, x0, base + 2, x1, base + 2, kF1Dim);
  const int tick = span <= 20 ? 5 : span <= 60 ? 10 : 30;
  for (int v = 0; v <= span; v += tick)
    f1_px(f, x0 + (int) std::lround((float) v / span * (x1 - x0)), base + 3, kF1Grey);
  snprintf(t, sizeof(t), "%ds", span);
  f1_text(f, f.w, base + 5, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
  if (nogap > 0 && wide) {
    snprintf(t, sizeof(t), "%u NO GAP", (unsigned) nogap);
    f1_text(f, f.w, 9, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
  }
  // Dots, from the leader back, stacked up where they'd touch
  int last_x = -99, level = 0, follow_x = -1, follow_y = -1;
  for (uint8_t i = 0; i < r.n; i++) {
    const F1Car &c = r.car[i];
    if (c.out)
      continue;
    const int32_t g = f1_gap(r, i);
    const uint8_t down = f1_laps_down(r, i);
    if (g < 0 && down == 0)
      continue;
    int x = down > 0 ? x1 : x0 + (int) std::lround((float) (g < span * 1000 ? g : span * 1000) / (span * 1000) * (x1 - x0));
    if (x - last_x < 4) {
      level++;
      x = last_x;
    } else {
      level = 0;
      last_x = x;
    }
    const int y = base - level * 4;
    if (y < 10)
      continue;
    if ((int) i == in.follow) {
      f1_box(f, x - 2, y - 2, x + 2, y + 2, kF1White);
      follow_x = x;
      follow_y = y;
    }
    f1_rect(f, x - 1, y - 1, x + 1, y + 1, c.rgb);
  }
  if (r.n > 0)
    f1_text(f, 0, 47, r.car[0].code, f1_on_black(r.car[0].rgb));
  if (follow_x >= 0 && in.follow > 0) {
    const F1Car &c = r.car[in.follow];
    char g[12];
    f1_gap_text(g, sizeof(g), f1_gap(r, (uint8_t) in.follow));
    if (g[0] != '\0' && wide)
      snprintf(t, sizeof(t), "%s +%s", c.code, g);
    else
      snprintf(t, sizeof(t), "%s", c.code);
    const int tw = f1_text_w(t, F1Font::F8);
    int lx = follow_x - f1_text_w(c.code, F1Font::F8) / 2;
    lx = lx < 18 ? 18 : (lx > f.w - tw ? f.w - tw : lx);
    f1_text(f, lx, 56, t, kF1White);
    f1_line(f, follow_x, follow_y + 3 > base + 4 ? follow_y + 3 : base + 4, follow_x, 54, kF1Grey);
  }
  (void) ps;
  f1_caution(f, r);
}

inline uint32_t f1_gap_rgb(int32_t ms) {
  return ms >= 2000 ? kF1White : ms >= 1000 ? kF1Yellow : ms >= 500 ? kF1Orange : kF1Red;
}

// The closest pair: the index of the car ahead (-1 for none), their gap, and
// how much it has changed a lap since the two were picked, 0 on that lap.
struct F1Battle {
  int a{-1};
  int32_t gap{0}, per_lap{0};
};

inline F1Battle f1_battle(const F1PageIn &in, F1PageState &ps, F1Race &r) {
  F1Battle b;
  if (f1_racing(r.kind) && r.state == F1State::IN && r.flag != F1Flag::CHECKER)
    b.a = f1_pick_battle(r, in.now_ms);
  if (b.a < 0)
    return b;
  const uint32_t ahead = r.car[b.a].id, chaser = r.car[b.a + 1].id;
  b.gap = f1_gap(r, (uint8_t) (b.a + 1)) - f1_gap(r, (uint8_t) b.a);
  if (ps.bat_a != ahead || ps.bat_b != chaser) {
    ps.bat_a = ahead;
    ps.bat_b = chaser;
    ps.bat_gap0 = b.gap;
    ps.bat_lap0 = r.lap;
  }
  if (r.lap > ps.bat_lap0 && ps.bat_gap0 >= 0)
    b.per_lap = (b.gap - ps.bat_gap0) / (int32_t) (r.lap - ps.bat_lap0);
  return b;
}

inline void f1_battle_scene(F1Frame &f, const F1PageIn &in, F1PageState &ps, F1Race &r) {
  const bool wide = f.w >= 128;
  char t[24];
  const F1Battle b = f1_battle(in, ps, r);
  const int a = b.a;
  if (a < 0) {
    f1_lap_text(t, sizeof(t), r, in.session);
    f1_text(f, 0, 0, t, kF1White);
    f1_text(f, f.w / 2, 26, "NO BATTLE", kF1Grey, wide ? F1Font::F12 : F1Font::F8, F1Align::CENTER);
    return;
  }
  const F1Car &ahead = r.car[a], &chaser = r.car[a + 1];
  const int32_t gap = b.gap;
  snprintf(t, sizeof(t), "FOR P%u", (unsigned) (a + 1));
  f1_text(f, 0, 0, t, kF1White);
  f1_flag_box(f, f1_text_w(t, F1Font::F8) + 3, 0, r.flag);
  char g[12];
  f1_gap_text(g, sizeof(g), gap, 4);
  char line[32];
  if (wide) {
    // The chaser left, the car ahead right, as they'd run on TV
    const F1Car *cars[2] = {&chaser, &ahead};
    const int xs[2] = {0, 98};
    for (int k = 0; k < 2; k++) {
      f1_rect(f, xs[k], 12, xs[k] + 29, 39, cars[k]->rgb);
      f1_text(f, xs[k] + 15, 18, cars[k]->code, f1_ink(cars[k]->rgb), F1Font::F16, F1Align::CENTER);
      snprintf(t, sizeof(t), "P%u", (unsigned) (k == 0 ? a + 2 : a + 1));
      f1_text(f, xs[k] + 15, 42, t, kF1Grey, F1Font::F8, F1Align::CENTER);
    }
    f1_text(f, 64, 10, g, f1_gap_rgb(gap), strlen(g) <= 4 ? F1Font::F32 : F1Font::F16, F1Align::CENTER);
    if (gap < 1000) {
      f1_rect(f, 42, 43, 85, 51, kF1Green);
      f1_text(f, 64, 43, "OVERTAKE", 0x000000, F1Font::F8, F1Align::CENTER);
    }
    const int32_t per = b.per_lap;
    if (per <= -50 || per >= 50) {
      char p[12];
      f1_gap_text(p, sizeof(p), per < 0 ? -per : per, 3);
      snprintf(line, sizeof(line), "%s %ss/LAP", per < 0 ? "CLOSING" : "LOSING", p);
      f1_text(f, 0, 56, line, per < 0 ? kF1Red : kF1Grey);
    }
    f1_lap_text(t, sizeof(t), r, in.session);
    f1_text(f, f.w, 56, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
  } else {
    const F1Car *cars[2] = {&chaser, &ahead};
    const int xs[2] = {0, 34};
    for (int k = 0; k < 2; k++) {
      f1_rect(f, xs[k], 10, xs[k] + 29, 25, cars[k]->rgb);
      f1_text(f, xs[k] + 15, 12, cars[k]->code, f1_ink(cars[k]->rgb), F1Font::F12, F1Align::CENTER);
    }
    f1_text(f, 32, 29, g, f1_gap_rgb(gap), F1Font::F16, F1Align::CENTER);
    if (gap < 1000) {
      f1_rect(f, 10, 47, 53, 55, kF1Green);
      f1_text(f, 32, 47, "OVERTAKE", 0x000000, F1Font::F8, F1Align::CENTER);
    }
    f1_lap_text(t, sizeof(t), r, in.session);
    f1_text(f, f.w, 0, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
  }
  f1_caution(f, r);
}

inline void f1_tri(F1Frame &f, int x, int y, bool up, uint32_t rgb) {
  for (int k = 0; k < 4; k++) {
    const int yy = up ? y + k : y + 3 - k;
    f1_line(f, x + 3 - k, yy, x + 3 + k, yy, rgb);
  }
}

// The gap from the followed driver to the car `other`, + behind, - ahead.
inline bool f1_rel_gap(const F1Race &r, int me, int other, int32_t &out) {
  const int32_t gm = f1_gap(r, (uint8_t) me), go = f1_gap(r, (uint8_t) other);
  if (gm < 0 || go < 0)
    return false;
  out = go - gm;
  return true;
}

inline void f1_driver_scene(F1Frame &f, const F1PageIn &in, F1PageState &ps) {
  const F1Race &r = *in.race;
  const bool wide = f.w >= 128;
  char t[24];
  if (in.follow < 0)
    return;
  const int me = in.follow;
  const F1Car &c = r.car[me];
  const uint8_t pos = (uint8_t) (me + 1);
  // A place gained or lost flashes the border for 3 s
  if (ps.drv_id == c.id && ps.drv_pos != pos && f1_racing(r.kind) && r.state == F1State::IN) {
    ps.drv_delta = (int8_t) (ps.drv_pos - pos);
    ps.drv_flash_ms = in.now_ms == 0 ? 1 : in.now_ms;
  }
  ps.drv_id = c.id;
  ps.drv_pos = pos;
  const bool flash = ps.drv_flash_ms != 0 && in.now_ms - ps.drv_flash_ms < 3000;
  if (flash && (in.now_ms - ps.drv_flash_ms) / 500 % 2 == 0) {
    const uint32_t k = ps.drv_delta > 0 ? kF1Green : kF1Red;
    f1_box(f, 0, 0, f.w - 1, f.h - 1, k);
    f1_box(f, 1, 1, f.w - 2, f.h - 2, k);
  }
  f1_lap_text(t, sizeof(t), r, in.session);
  f1_text(f, 2, 0, t, kF1Grey);
  f1_flag_box(f, 2 + f1_text_w(t, F1Font::F8) + 2, 0, r.flag);
  snprintf(t, sizeof(t), c.out ? "OUT" : "P%u", (unsigned) pos);
  const uint32_t mine = f1_on_black(c.rgb);
  const int ahead = me - 1, behind = me + 1 < r.n && !r.car[me + 1].out ? me + 1 : -1;
  char g[12], row[20];
  if (wide) {
    f1_text(f, 2, 11, t, kF1White, F1Font::F32);
    f1_rect(f, 2, 46, 3, 59, c.rgb);
    f1_text(f, 6, 45, c.code, mine, F1Font::F16);
    if (flash && ps.drv_delta != 0) {
      snprintf(row, sizeof(row), "%+d", (int) ps.drv_delta);
      f1_text(f, 34, 49, row, ps.drv_delta > 0 ? kF1Green : kF1Red);
    }
    const int x0 = 52;
    if (ahead >= 0) {
      int32_t d;
      f1_tri(f, x0, 14, true, kF1Green);
      f1_rect(f, x0 + 9, 12, x0 + 10, 23, r.car[ahead].rgb);
      f1_text(f, x0 + 13, 12, r.car[ahead].code, kF1White, F1Font::F12);
      if (f1_rel_gap(r, me, ahead, d)) {
        f1_gap_text(g, sizeof(g), -d, 4);
        snprintf(row, sizeof(row), "-%s", g);
        f1_text(f, f.w - 2, 12, row, kF1White, F1Font::F12, F1Align::RIGHT);
      }
    } else if (f1_racing(r.kind) && r.state == F1State::IN) {
      f1_text(f, x0, 12, "LEADING", kF1Green, F1Font::F12);
    }
    if (behind >= 0) {
      int32_t d;
      f1_tri(f, x0, 30, false, kF1Red);
      f1_rect(f, x0 + 9, 28, x0 + 10, 39, r.car[behind].rgb);
      f1_text(f, x0 + 13, 28, r.car[behind].code, kF1White, F1Font::F12);
      if (f1_rel_gap(r, me, behind, d)) {
        f1_gap_text(g, sizeof(g), d, 4);
        snprintf(row, sizeof(row), "+%s", g);
        f1_text(f, f.w - 2, 28, row, kF1White, F1Font::F12, F1Align::RIGHT);
      }
    }
    // Places from the grid
    if (c.grid != 0 && f1_racing(r.kind) && r.state != F1State::PRE && !c.out) {
      const int d = (int) c.grid - (int) pos;
      if (d != 0)
        snprintf(row, sizeof(row), "%+d VS GRID", d);
      else
        snprintf(row, sizeof(row), "= GRID");
      f1_text(f, f.w - 2, 54, row, d > 0 ? kF1Green : d < 0 ? kF1Red : kF1Grey, F1Font::F8, F1Align::RIGHT);
    }
  } else {
    // One panel: "P" small, the place in big digits
    if (c.out) {
      f1_text(f, 0, 14, "OUT", kF1White, F1Font::F16);
    } else {
      f1_text(f, 0, 10, "P", kF1Grey);
      snprintf(t, sizeof(t), "%u", (unsigned) pos);
      f1_text(f, 6, 9, t, kF1White, F1Font::F32);
    }
    f1_text(f, f.w - 1, 12, c.code, mine, F1Font::F12, F1Align::RIGHT);
    f1_rect(f, f.w - 3, 26, f.w - 2, 37, c.rgb);
    if (ahead >= 0) {
      int32_t d;
      f1_tri(f, 0, 46, true, kF1Green);
      snprintf(row, sizeof(row), "%s", r.car[ahead].code);
      if (f1_rel_gap(r, me, ahead, d)) {
        f1_gap_text(g, sizeof(g), -d, 4);
        snprintf(row, sizeof(row), "%s -%s", r.car[ahead].code, g);
      }
      f1_text(f, 9, 45, row, kF1White);
    }
    if (behind >= 0) {
      int32_t d;
      f1_tri(f, 0, 56, false, kF1Red);
      snprintf(row, sizeof(row), "%s", r.car[behind].code);
      if (f1_rel_gap(r, me, behind, d)) {
        f1_gap_text(g, sizeof(g), d, 4);
        snprintf(row, sizeof(row), "%s +%s", r.car[behind].code, g);
      }
      f1_text(f, 9, 55, row, kF1White);
    }
  }
  f1_caution(f, r);
}

// The running order: practice, qualifying, or no picked scene to show.
inline void f1_order_screen(F1Frame &f, const F1PageIn &in) {
  const F1Race &r = *in.race;
  const bool wide = f.w >= 128;
  char t[24], g[12];
  f1_lap_text(t, sizeof(t), r, in.session);
  f1_text(f, 0, 0, t, kF1White);
  f1_flag_box(f, f1_text_w(t, F1Font::F8) + 3, 0, r.flag);
  // Six rows; the followed driver takes the last if it is further back
  const uint8_t rows = 6;
  for (uint8_t k = 0; k < rows && k < r.n; k++) {
    uint8_t i = k;
    if (k == rows - 1 && in.follow >= rows)
      i = (uint8_t) in.follow;
    const F1Car &c = r.car[i];
    const int y = 9 + k * 9;
    snprintf(t, sizeof(t), "%u", (unsigned) (i + 1));
    f1_text(f, wide ? 12 : 10, y, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
    f1_rect(f, wide ? 14 : 12, y, wide ? 15 : 13, y + 6, c.rgb);
    f1_text(f, wide ? 18 : 16, y, c.code, (int) i == in.follow ? kF1Yellow : kF1White);
    const int32_t gap = f1_gap(r, i);
    const uint8_t down = f1_laps_down(r, i);
    if (c.out)
      snprintf(t, sizeof(t), "OUT");
    else if (i == 0 && f1_racing(r.kind) && r.state != F1State::PRE)
      snprintf(t, sizeof(t), wide ? "LEADER" : "");
    else if (gap > 0) {
      f1_gap_text(g, sizeof(g), gap, wide ? 6 : 4);
      snprintf(t, sizeof(t), "+%s", g);
    } else if (down > 0)
      snprintf(t, sizeof(t), "+%uL", (unsigned) down);
    else
      t[0] = '\0';
    f1_text(f, f.w, y, t, c.out ? kF1Red : kF1Grey, F1Font::F8, F1Align::RIGHT);
  }
  f1_caution(f, r);
}

inline void f1_block(F1Frame &f, int x, int y, const F1Car *c, int w, int h, F1Font font) {
  if (c == nullptr)
    return;
  f1_rect(f, x, y, x + w - 1, y + h - 1, c->rgb);
  f1_text(f, x + w / 2, y + (h - f1_cell_h(font)) / 2, c->code, f1_ink(c->rgb), font, F1Align::CENTER);
}

inline void f1_moment_screen(F1Frame &f, const F1PageIn &in) {
  const F1Race &r = *in.race;
  const F1Moment &m = in.dir->playing;
  const uint32_t age = in.now_ms - in.dir->play_ms;
  const bool wide = f.w >= 128;
  char t[26];
  switch (m.kind) {
    case F1MomentKind::LIGHTS: {
      // Five columns of red lights, one more each second, then all out
      const bool gone = age >= 5600;
      const uint32_t on = gone ? 0 : (age / 1000 + 1 > 5 ? 5 : age / 1000 + 1);
      const int step = wide ? 22 : 12, x0 = wide ? 14 : 3, cw = wide ? 14 : 10, rad = wide ? 5 : 3;
      for (uint32_t i = 0; i < 5; i++) {
        const int x = x0 + (int) i * step;
        f1_rect(f, x - 1, 4, x + cw - 1, wide ? 34 : 24, 0x191919);
        for (int j = 0; j < 2; j++)
          f1_disc(f, x + cw / 2 - 1, (wide ? 11 : 9) + j * (wide ? 15 : 10), rad, i < on ? kF1Red : 0x320000);
      }
      if (gone) {
        f1_text(f, f.w / 2, wide ? 40 : 32, "LIGHTS OUT", kF1White, wide ? F1Font::F16 : F1Font::F8,
                F1Align::CENTER);
        f1_text(f, f.w / 2, wide ? 56 : 44, wide ? "AND AWAY WE GO" : "AWAY WE GO", kF1Green, F1Font::F8,
                F1Align::CENTER);
      }
      break;
    }
    case F1MomentKind::OVERTAKE: {
      const F1Car *a = f1_find(r, m.a), *b = f1_find(r, m.b);
      snprintf(t, sizeof(t), "FOR P%u", (unsigned) m.pos);
      f1_text(f, 0, 0, t, kF1White);
      float u = ((float) age - 500.0f) / 2500.0f;
      u = u < 0 ? 0 : (u > 1 ? 1 : u);
      u = u * u * (3 - 2 * u);
      if (wide) {
        f1_block(f, 52, 14, b, 36, 16, F1Font::F16);
        f1_block(f, (int) std::lround(12 + u * 76), 32, a, 36, 16, F1Font::F16);
      } else {
        f1_block(f, 22, 12, b, 24, 12, F1Font::F12);
        f1_block(f, (int) std::lround(2 + u * 38), 26, a, 24, 12, F1Font::F12);
      }
      if (age >= 3000 && a != nullptr && b != nullptr) {
        snprintf(t, sizeof(t), wide ? "%s PASSES %s" : "%s > %s", a->code, b->code);
        f1_text(f, f.w / 2, wide ? 52 : 44, t, kF1White, F1Font::F8, F1Align::CENTER);
      }
      break;
    }
    case F1MomentKind::FINISH: {
      if (age < 5000) {
        // A waving chequered flag, and the winner
        for (int gx = 0; gx < f.w; gx += 8) {
          const int off = (int) std::lround(3 * f1_wave(gx / 18.0f + age / 250.0f));
          for (int gy = -8; gy < f.h + 8; gy += 8)
            if (((gx / 8) + ((gy + 8) / 8)) % 2 == 0)
              f1_rect(f, gx, gy + off, gx + 7, gy + off + 7, kF1White);
        }
        const F1Car *w = f1_find(r, m.podium[0]);
        if (w != nullptr) {
          f1_rect(f, wide ? 20 : 4, 20, wide ? 107 : 59, 43, 0x000000);
          snprintf(t, sizeof(t), "%s WINS", w->code);
          f1_text(f, f.w / 2, wide ? 24 : 27, t, kF1White, wide ? F1Font::F16 : F1Font::F8, F1Align::CENTER);
        }
      } else {
        // The podium: P2 left, P1 in the middle, P3 right
        static const int kIdx[3] = {1, 0, 2};
        const int bw = wide ? 40 : 21, gap = wide ? 2 : 0;
        const int tops[3] = {30, 22, 38};
        for (int k = 0; k < 3; k++) {
          const F1Car *c = f1_find(r, m.podium[kIdx[k]]);
          if (c == nullptr)
            continue;
          const int x = k * (bw + gap) + (wide ? 2 : 0), top = tops[k];
          f1_rect(f, x, top, x + bw - 1, f.h - 1, 0x282828);
          snprintf(t, sizeof(t), "%d", kIdx[k] + 1);
          f1_text(f, x + bw / 2, top + 2, t, kF1White, wide ? F1Font::F16 : F1Font::F8, F1Align::CENTER);
          f1_block(f, x + 1, top - (wide ? 14 : 10), c, bw - 2, wide ? 12 : 9, wide ? F1Font::F12 : F1Font::F8);
        }
      }
      break;
    }
    default:
      break;
  }
}

// Words wrapped onto up to `max_lines` centred lines in a font, from y;
// "GRAND PRIX" becomes "GP" when the name doesn't fit otherwise. Returns
// the y after the last line.
inline int f1_wrap(F1Frame &f, int y, const char *words, F1Font font, uint32_t rgb, int max_lines) {
  char buf[48];
  snprintf(buf, sizeof(buf), "%s", words);
  const int fit = f.w / f1_cell_w(font), most = (int) sizeof(F1Text::s) - 1;
  const int per = fit < most ? fit : most;
  // Two lines can hold 24 letters but not "SAUDI ARABIAN" on the first 12.
  char *gp = strstr(buf, " GRAND PRIX");
  if (gp != nullptr && ((int) strlen(buf) > per * max_lines || gp - buf > per))
    memcpy(gp, " GP", 4);
  int lines = 0;
  char *p = buf;
  while (*p != '\0' && lines < max_lines) {
    while (*p == ' ')
      p++;
    char *end = p;
    char *cut = nullptr;
    while (*end != '\0' && end - p <= per) {
      if (*end == ' ')
        cut = end;
      else if (*end == '-' && end - p < per && strstr(p, " GP") != nullptr)
        cut = end + 1;
      end++;
    }
    char line[48];
    if (*end == '\0' && end - p <= per)
      cut = end;
    else if (cut == nullptr)
      cut = p + per;  // one word longer than a line: cut
    snprintf(line, sizeof(line), "%.*s", (int) (cut - p), p);
    f1_text(f, f.w / 2, y, line, rgb, font, F1Align::CENTER);
    y += f1_cell_h(font) + 1;
    lines++;
    p = *cut == '\0' ? cut : cut + (*cut == ' ' ? 1 : 0);
  }
  return y;
}

inline void f1_next_screen(F1Frame &f, const F1PageIn &in) {
  const bool wide = f.w >= 128;
  char t[24];
  f1_text(f, f.w / 2, 1, "NEXT", kF1Grey, F1Font::F8, F1Align::CENTER);
  const bool smaller = strstr(in.next_title, " GP") != nullptr && f1_text_w(in.next_title, F1Font::F12) > f.w;
  const F1Font font = smaller ? F1Font::F8 : F1Font::F12;
  int y = wide ? f1_wrap(f, 11, in.next_title, font, kF1White, 1) + 2
               : f1_wrap(f, 10, in.next_title, F1Font::F8, kF1White, 2) + 1;
  f1_text(f, f.w / 2, y, in.next_what, kF1Yellow, F1Font::F8, F1Align::CENTER);
  f1_text(f, f.w / 2, y + 9, in.next_when, kF1White, F1Font::F8, F1Align::CENTER);
  if (in.next_in_s >= 0) {
    f1_countdown(t, sizeof(t), in.next_in_s);
    f1_text(f, f.w / 2, wide ? 48 : 55, t, kF1Grey, wide ? F1Font::F12 : F1Font::F8, F1Align::CENTER);
  }
}

// Fly the track (racing_fly.h, included at the end of this file)
inline void f1_fly_scene(F1Frame &f, const F1PageIn &in, F1PageState &ps);

}  // namespace detail

// Draws one frame. The page calls this a few times a second; ps carries the
// dots' glide and trails, the place your driver last had, the battle's start.
inline F1Screen f1_draw(F1Frame &f, const F1PageIn &in, F1PageState &ps) {
  f.nt = 0;
  if (f.px != nullptr)
    memset(f.px, 0, sizeof(uint16_t) * (f.stride > 0 ? f.stride : f.w) * f.h);
  ps.frame++;
  if (in.msg_title[0] != '\0') {
    const bool wide = f.w >= 128;
    const F1Font tf = f1_text_w(in.msg_title, F1Font::F12) <= f.w ? F1Font::F12 : F1Font::F8;
    const int y = detail::f1_wrap(f, wide ? 14 : 10, in.msg_title, tf, kF1White, 2);
    detail::f1_wrap(f, y + 6, in.msg_sub, F1Font::F8, kF1Grey, 2);
    return F1Screen::MESSAGE;
  }
  if (!in.live || in.race == nullptr || in.race->n == 0 || in.dir == nullptr) {
    detail::f1_next_screen(f, in);
    return F1Screen::NEXT;
  }
  F1Race &r = *in.race;
  if (in.dir->playing.kind != F1MomentKind::NONE) {
    detail::f1_moment_screen(f, in);
    return F1Screen::MOMENT;
  }
  switch (in.dir->scene) {
    case F1Scene::TRACK:
      detail::f1_track_scene(f, in, ps);
      return F1Screen::SCENE;
    case F1Scene::RIBBON:
      detail::f1_ribbon_scene(f, in, ps);
      return F1Screen::SCENE;
    case F1Scene::BATTLE:
      detail::f1_battle_scene(f, in, ps, r);
      return F1Screen::SCENE;
    case F1Scene::DRIVER:
      detail::f1_driver_scene(f, in, ps);
      return F1Screen::SCENE;
    case F1Scene::FLY:
      detail::f1_fly_scene(f, in, ps);
      return F1Screen::SCENE;
    default:
      detail::f1_order_screen(f, in);
      return F1Screen::ORDER;
  }
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#include "racing_fly.h"
