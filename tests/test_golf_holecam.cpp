// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The golf hole cam: the shots planned to fit a real score (golf_shots.h),
// the replay's timing and ball (golf_holecam.h) and its painted frames
// (golf_holecam_draw.h).
//
// Recorded games, from ESPN's scoreboard for the final rounds:
// - Sami Valimaki, RSM Classic 2026, round 4: hole 11, par 4, 437 yards,
//   a birdie 3. His round: 4 4 3 4 4 3 5 4 4 4 3 4 3 4 5 3 3 4.
// - Jordan Spieth, the Masters 2026, round 4: hole 13 (Azalea), par 5,
//   545 yards, an eagle 3, on the packed Augusta hole. His round:
//   3 5 3 3 4 4 4 5 4 4 4 3 3 4 5 3 4 3.
// Expected colours are the mockup's RGB turned to RGB565 by hand; expected
// times add up the mockup's part lengths by hand. Build with `make` in tests/.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "golf_holecam_draw.h"

using namespace golf;

static long checks = 0;
static long failures = 0;

#define CHECK(cond, ...)                               \
  do {                                                 \
    checks++;                                          \
    if (!(cond)) {                                     \
      failures++;                                      \
      std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      std::printf(__VA_ARGS__);                        \
      std::printf("\n");                               \
    }                                                  \
  } while (0)

// The RSM Classic at Sea Island (Seaside): par and yards, holes 1 to 18.
static const int kRsmPar[18] = {4, 4, 3, 4, 4, 3, 5, 4, 4, 4, 4, 3, 4, 4, 5, 4, 3, 4};
static const int kRsmYards[18] = {432, 396, 214, 429, 426, 192, 581, 371, 480, 436, 437, 224, 421, 446, 565, 441, 196, 470};
static const int kValimakiR4[18] = {4, 4, 3, 4, 4, 3, 5, 4, 4, 4, 3, 4, 3, 4, 5, 3, 3, 4};
// The Masters at Augusta National.
static const int kMastersYards[18] = {445, 585, 350, 240, 495, 180, 450, 570, 460, 495, 520, 155, 545, 440, 550, 170, 450, 465};
static const int kSpiethR4[18] = {3, 5, 3, 3, 4, 4, 4, 5, 4, 4, 4, 3, 3, 4, 5, 3, 4, 3};
// One seed per event for its generated holes.
static const uint32_t kRsmSeed = 2026u * 100u + 11u;

// RGB565 of the mockup's colours, worked out by hand: r >> 3 << 11 | g >> 2 << 5 | b >> 3.
static const uint16_t k565Rough = 0x0941;      // (8, 40, 10): 1, 10, 1
static const uint16_t k565Fairway = 0x1B83;    // (28, 112, 28): 3, 28, 3
static const uint16_t k565Fairway2 = 0x2404;   // (34, 128, 32): 4, 32, 4
static const uint16_t k565Fringe = 0x24A5;     // (36, 150, 40): 4, 37, 5
static const uint16_t k565Green = 0x3E28;      // (60, 196, 64): 7, 49, 8
static const uint16_t k565Green2 = 0x4688;     // (66, 208, 70): 8, 52, 8
static const uint16_t k565Tee = 0x3546;        // (48, 170, 54): 6, 42, 6
static const uint16_t k565Sand = 0xD58C;       // (210, 178, 96): 26, 44, 12
static const uint16_t k565Sand2 = 0xBCCA;      // (186, 154, 80): 23, 38, 10
static const uint16_t k565Pole = 0xCE59;       // (200, 200, 200): 25, 50, 25
static const uint16_t k565Ball = 0xFFFF;
static const uint16_t k565Sky = 0x0065;        // (6, 14, 40): 0, 3, 5
static const uint16_t k565Edge = 0x4228;       // (70, 70, 70): 8, 17, 8
static const uint16_t k565ClubHead = 0xDEFC;   // (220, 220, 230): 27, 55, 28
static const uint16_t k565CupRim = 0x7F2F;     // (120, 230, 120): 15, 57, 15
static const uint16_t k565Orange = 0xFBC0;     // (255, 120, 0): 31, 30, 0
static const uint16_t k565BandRed = 0x78A2;    // (127, 20, 20), red at half: 15, 5, 2
static const uint16_t k565BandGold = 0x7AC0;   // (127, 88, 0), gold at half: 15, 22, 0
static const uint32_t kOrange = 0xFF7800;

static bool fairway_or_green(uint16_t c) {
  return c == k565Fairway || c == k565Fairway2 || c == k565Green || c == k565Green2 || c == k565Fringe;
}
static bool on_green(uint16_t c) { return c == k565Green || c == k565Green2; }
static bool sand(uint16_t c) { return c == k565Sand || c == k565Sand2; }

static const PackedCourse *find_course(const char *key) {
  for (size_t i = 0; i < kCourseCount; i++)
    if (std::strcmp(kCourses[i].key, key) == 0) return &kCourses[i];
  return nullptr;
}

static const PackedHole *find_hole(const PackedCourse &c, int n) {
  for (int i = 0; i < c.hole_count; i++)
    if (c.holes[i].number == n) return &c.holes[i];
  return nullptr;
}

// A frame and the hole's background, painted the way the page will.
struct Painted {
  std::vector<uint16_t> frame, hole, green;
  CamCanvas fc, hc, gc;
  Painted(const CamScene &s, int w, int h) : frame(w * h, 0x1234), hole(s.area.w * s.area.h), green(s.area.w * s.area.h) {
    fc = {frame.data(), w, h, 0};
    hc = {hole.data(), s.area.w, s.area.h, 0};
    gc = {green.data(), s.area.w, s.area.h, 0};
    paint_hole(hc, s.hole);
    paint_green(gc, s.hole, s.area);
  }
  uint16_t at(int x, int y) const { return fc.get(x, y); }
  // The background under a point in hole space.
  uint16_t bg(const CamScene &s, GenPoint p) const {
    const CamPx q = cam_hole_px(s.area, p);
    return hc.get(cam_round(q.x) - s.area.x, cam_round(q.y) - s.area.y);
  }
  uint16_t green_bg(const CamScene &s, GenPoint p) const {
    const CamPx q = cam_green_px(s.area, s.hole, p);
    return gc.get(cam_round(q.x) - s.area.x, cam_round(q.y) - s.area.y);
  }
};

static bool same_point(GenPoint a, GenPoint b) { return a.u == b.u && a.v == b.v; }

// The rules every plan keeps, whatever the hole and score.
static void check_plan(const CamScene &s, int strokes, const Painted &p, const char *what) {
  const ShotPlan &pl = s.plan;
  CHECK(pl.count == strokes, "%s: %d shots for %d strokes", what, pl.count, strokes);
  if (pl.count == 0) return;
  CHECK(same_point(pl.shots[0].from, s.hole.path[0]), "%s: first shot from the tee", what);
  CHECK(same_point(pl.shots[pl.count - 1].to, s.hole.cup), "%s: last shot ends in the cup", what);
  for (int i = 0; i < pl.count; i++) {
    const Shot &sh = pl.shots[i];
    CHECK(sh.holed == (i == pl.count - 1), "%s: shot %d holed %d", what, i + 1, sh.holed);
    if (i > 0) CHECK(same_point(sh.from, pl.shots[i - 1].to), "%s: shot %d starts where %d stopped", what, i + 1, i);
    CHECK(sh.to.u >= 0 && sh.to.u <= 1 && sh.to.v >= 0 && sh.to.v <= 1, "%s: shot %d ends off the hole (%.3f, %.3f)", what,
          i + 1, sh.to.u, sh.to.v);
    // The putts come last, and only putts are on the close-up.
    if (i >= pl.count - pl.putts)
      CHECK(is_putt(sh.kind), "%s: shot %d should be a putt", what, i + 1);
    else
      CHECK(!is_putt(sh.kind), "%s: shot %d is a putt before the full shots end", what, i + 1);
    if (sh.kind == ShotKind::CURL) CHECK(i == pl.count - 2, "%s: the curl is the putt before the last", what);
    // Where each full shot stops: the fairway or the green, a bunker only for a wasted one.
    if (!is_putt(sh.kind) && !sh.holed) {
      const uint16_t c = p.bg(s, sh.to);
      const bool ok = fairway_or_green(c) || (sh.wasted && sand(c));
      CHECK(ok, "%s: shot %d (%s) stops on colour %04X at (%.3f, %.3f)", what, i + 1, sh.wasted ? "wasted" : "regulation",
            c, sh.to.u, sh.to.v);
    }
    // The shot before the putts finishes on the green, as the close-up shows it.
    if (!is_putt(sh.kind) && i == pl.count - pl.putts - 1 && pl.putts > 0)
      CHECK(on_green(p.green_bg(s, sh.to)), "%s: shot %d onto the green lands on %04X", what, i + 1, p.green_bg(s, sh.to));
    if (is_putt(sh.kind))
      CHECK(on_green(p.green_bg(s, sh.from)), "%s: putt %d from %04X in the close-up", what, i + 1, p.green_bg(s, sh.from));
  }
}

// The ball stays on the drawing area all the way through, and ends in the cup.
static void check_ball(const CamScene &s, const char *what) {
  const CamArea &a = s.area;
  int outside = 0;
  for (float t = 0; t <= s.tl.duration + 0.5f; t += 1.0f / 30) {
    const CamBall b = cam_ball(s.hole, s.plan, s.tl, a, t);
    const int x = cam_round(b.x), y = cam_round(b.y);
    if (x < a.x || x > a.x + a.w - 1 || y < a.y || y > a.y + a.h - 1) {
      if (outside++ == 0) std::printf("  %s: ball at (%d, %d) at %.2f s\n", what, x, y, t);
    }
  }
  CHECK(outside == 0, "%s: the ball left the area on %d frames", what, outside);
  const CamBall end = cam_ball(s.hole, s.plan, s.tl, a, s.tl.duration + 1);
  const CamPx cup = end.view == CamView::HOLE ? cam_hole_px(a, s.hole.cup) : cam_green_px(a, s.hole, s.hole.cup);
  CHECK(end.x == cup.x && end.y == cup.y, "%s: the ball ends at (%.1f, %.1f), the cup is at (%.1f, %.1f)", what, end.x, end.y,
        cup.x, cup.y);
}

static float dist(GenPoint a, GenPoint b) { return std::sqrt((a.u - b.u) * (a.u - b.u) + (a.v - b.v) * (a.v - b.v)); }

// Valimaki's birdie on 11: a drive, an approach onto the green, one putt.
static void test_valimaki_birdie(int w, int h) {
  char what[64];
  std::snprintf(what, sizeof what, "Valimaki 11 at %dx%d", w, h);
  const GenHole g = gen_hole(11, kRsmPar[10], kRsmYards[10], kRsmSeed);
  const int strokes = kValimakiR4[10];
  CHECK(strokes == 3 && kRsmPar[10] == 4, "the recorded birdie");
  const CamScene s = cam_scene(g, strokes, 4, w, h);
  Painted p(s, w, h);
  check_plan(s, strokes, p, what);
  check_ball(s, what);
  const ShotPlan &pl = s.plan;
  CHECK(pl.shots[0].kind == ShotKind::DRIVE && pl.shots[1].kind == ShotKind::APPROACH && pl.shots[2].kind == ShotKind::PUTT,
        "%s: drive, approach, putt", what);
  CHECK(pl.putts == 1, "%s: %d putts", what, pl.putts);

  // The timeline: intro, two full shots, the zoom, one putt, the drop, the result.
  const CamTimeline &tl = s.tl;
  static const CamSeg kWant[12] = {CamSeg::INTRO, CamSeg::SWING, CamSeg::FLIGHT, CamSeg::SETTLE, CamSeg::SWING, CamSeg::FLIGHT,
                                   CamSeg::SETTLE, CamSeg::ZOOM, CamSeg::STROKE, CamSeg::PUTT, CamSeg::DROP, CamSeg::RESULT};
  CHECK(tl.count == 12, "%s: %d parts", what, tl.count);
  for (int i = 0; i < 12 && i < tl.count; i++) CHECK(tl.seg[i].kind == kWant[i], "%s: part %d", what, i);
  const float d0 = 0.6f + 1.6f * std::fmin(1.0f, dist(pl.shots[0].from, pl.shots[0].to));
  const float d1 = 0.6f + 1.6f * std::fmin(1.0f, dist(pl.shots[1].from, pl.shots[1].to));
  const float want = 1.2f + (0.9f + d0 + 0.45f) + (0.9f + d1 + 0.45f) + 0.5f + 0.5f + 1.5f + 0.8f + 2.8f;
  CHECK(std::fabs(tl.duration - want) < 1e-4f, "%s: %.3f s, want %.3f", what, tl.duration, want);
  struct At {
    float t;
    CamSeg kind;
    int shot;
    CamView view;
  };
  const float flight0 = 1.2f + 0.9f;
  const float swing1 = flight0 + d0 + 0.45f;
  const float zoom = swing1 + 0.9f + d1 + 0.45f;
  const At at[] = {
      {0.6f, CamSeg::INTRO, -1, CamView::HOLE},
      {1.65f, CamSeg::SWING, 0, CamView::HOLE},
      {flight0 + d0 / 2, CamSeg::FLIGHT, 0, CamView::HOLE},
      {flight0 + d0 + 0.2f, CamSeg::SETTLE, 0, CamView::HOLE},
      {swing1 + 0.1f, CamSeg::SWING, 1, CamView::HOLE},
      {zoom + 0.25f, CamSeg::ZOOM, 2, CamView::ZOOM},
      {zoom + 0.75f, CamSeg::STROKE, 2, CamView::GREEN},
      {zoom + 1.0f + 0.75f, CamSeg::PUTT, 2, CamView::GREEN},
      {zoom + 2.5f + 0.4f, CamSeg::DROP, 2, CamView::GREEN},
      {want - 0.1f, CamSeg::RESULT, 2, CamView::GREEN},
      {want + 5, CamSeg::RESULT, 2, CamView::GREEN},
  };
  for (const At &x : at) {
    const CamPhase ph = cam_phase(tl, x.t);
    CHECK(ph.kind == x.kind && ph.shot == x.shot && ph.view == x.view, "%s: at %.2f s part %d shot %d view %d", what, x.t,
          static_cast<int>(ph.kind), ph.shot, static_cast<int>(ph.view));
  }
  CHECK(std::fabs(cam_phase(tl, 1.65f).k - 0.5f) < 1e-4f, "%s: half way through the first swing", what);
  CHECK(cam_shots_done(tl, flight0 + d0 + 0.01f) == 1 && cam_shots_done(tl, want) == 3, "%s: shots done", what);

  // The ball at the tee during the intro: tee 1/127 of u per pixel across,
  // 1/(area height - 1) down from row 8.
  const CamArea &a = s.area;
  CHECK(a.x == 0 && a.y == 8 && a.w == w && a.h == (w >= 128 ? h - 8 : 48), "%s: area", what);
  const CamBall b0 = cam_ball(s.hole, pl, tl, a, 0.6f);
  CHECK(std::fabs(b0.x - g.path[0].u * (w - 1)) < 1e-3f && std::fabs(b0.y - (8 + g.path[0].v * (a.h - 1))) < 1e-3f,
        "%s: ball on the tee at (%.2f, %.2f)", what, b0.x, b0.y);
  // At the result the close-up holds the cup 68% across, half way down.
  const CamBall bend = cam_ball(s.hole, pl, tl, a, want);
  CHECK(std::fabs(bend.x - 0.68f * w) < 1e-3f && std::fabs(bend.y - (8 + a.h / 2.0f)) < 1e-3f, "%s: ball in the cup (%.2f, %.2f)",
        what, bend.x, bend.y);

  // Painted pixels. The intro: the header is black, the ball white on the
  // tee with the golfer's shirt beside it, the cup black under a grey pole.
  draw_holecam(p.fc, s, p.hole.data(), p.green.data(), 0.1f, kOrange);
  const int tx = cam_round(b0.x), ty = cam_round(b0.y);
  CHECK(p.at(5, 3) == 0 && p.at(w - 1, 7) == 0, "%s: header black", what);
  CHECK(p.at(tx, ty) == k565Ball, "%s: ball on the tee %04X", what, p.at(tx, ty));
  CHECK(p.at(tx - 1, ty) == k565Orange, "%s: golfer's shirt %04X", what, p.at(tx - 1, ty));
  const CamPx cup = cam_hole_px(a, s.hole.cup);
  const int cx = cam_round(cup.x), cy = cam_round(cup.y);
  CHECK(p.at(cx, cy) == 0, "%s: cup black %04X", what, p.at(cx, cy));
  CHECK(p.at(cx, cy - 3) == k565Pole, "%s: pole %04X", what, p.at(cx, cy - 3));
  if (h - a.y - a.h > 0) CHECK(p.at(10, h - 2) == 0, "%s: footer black", what);

  // The first swing at address (k 0.05): the inset's edge and sky, the cap
  // in the shirt's colour, the ball by the feet and the club head at
  // 78 degrees: shoulder (7, 9) in the box, hand 3 px on at (7.62, 11.93),
  // head 7 px further at (9.08, 18.78), so box (9, 19).
  draw_holecam(p.fc, s, p.hole.data(), p.green.data(), 1.2f + 0.045f, kOrange);
  int found = 0;
  const int xs[2] = {1, w - kInsetW - 1}, ys[2] = {9, 8 + a.h - kInsetH - 1};
  for (int ix : xs)
    for (int iy : ys) {
      if (p.at(ix, iy) != k565Edge || p.at(ix + kInsetW - 1, iy + kInsetH - 1) != k565Edge) continue;
      found++;
      CHECK(p.at(ix + 2, iy + 2) == k565Sky, "%s: inset sky %04X", what, p.at(ix + 2, iy + 2));
      CHECK(p.at(ix + 6, iy + 4) == k565Orange, "%s: cap %04X", what, p.at(ix + 6, iy + 4));
      CHECK(p.at(ix + 12, iy + 18) == k565Ball, "%s: inset ball %04X", what, p.at(ix + 12, iy + 18));
      CHECK(p.at(ix + 9, iy + 19) == k565ClubHead, "%s: club head %04X", what, p.at(ix + 9, iy + 19));
    }
  CHECK(found == 1, "%s: %d insets", what, found);

  // The result on the close-up: the cup black, its rim light green, and on
  // two panels the band's top line in birdie red at half strength.
  draw_holecam(p.fc, s, p.hole.data(), p.green.data(), want - 0.1f, kOrange);
  const int ux = cam_round(0.68f * w), uy = 8 + a.h / 2;
  CHECK(p.at(ux, uy) == 0, "%s: cup %04X", what, p.at(ux, uy));
  if (w >= 128) {
    CHECK(p.at(ux + 2, uy) == 0 && p.at(ux + 3, uy) == k565CupRim, "%s: cup 2 px across, rim %04X", what, p.at(ux + 3, uy));
    CHECK(p.at(0, h - 14) == k565BandRed && p.at(w - 1, h - 14) == k565BandRed, "%s: band line %04X", what, p.at(0, h - 14));
    CHECK(p.at(64, h - 13) == 0 && p.at(64, h - 1) == 0, "%s: band black", what);
  } else {
    CHECK(p.at(ux + 1, uy + 1) == 0 && p.at(ux + 2, uy) == k565CupRim, "%s: small cup, rim %04X", what, p.at(ux + 2, uy));
  }
  // The same frame with the close-up painted on the spot instead of copied.
  std::vector<uint16_t> copy = p.frame;
  draw_holecam(p.fc, s, p.hole.data(), nullptr, want - 0.1f, kOrange);
  CHECK(copy == p.frame, "%s: painting the close-up per frame matches the copy", what);
}

// Spieth's eagle on Augusta's 13th, the real hole: drive, approach onto the
// green, one putt.
static void test_spieth_eagle(int w, int h) {
  char what[64];
  std::snprintf(what, sizeof what, "Spieth 13 at %dx%d", w, h);
  const PackedCourse *c = find_course("augusta");
  CHECK(c != nullptr, "augusta is packed");
  if (!c) return;
  const PackedHole *ph = find_hole(*c, 13);
  CHECK(ph && ph->par == 5, "13 is a par 5");
  if (!ph) return;
  const int strokes = kSpiethR4[12];
  CHECK(strokes == 3, "the recorded eagle");
  const CamScene s = cam_scene(*c, *ph, kMastersYards[12], strokes, 13, w, h);
  Painted p(s, w, h);
  check_plan(s, strokes, p, what);
  check_ball(s, what);
  const ShotPlan &pl = s.plan;
  CHECK(pl.shots[0].kind == ShotKind::DRIVE && pl.shots[1].kind == ShotKind::APPROACH && pl.shots[2].kind == ShotKind::PUTT,
        "%s: drive, approach, putt", what);
  // The tee is on the left, the green on the right, and the cup on the
  // green's outline, which is painted plain green. On a 256 x 64 screen the
  // hole keeps its shape, in the middle of the area.
  CHECK(w >= 256 ? s.hole.path[0].u < 0.3f && s.hole.cup.u > 0.6f : s.hole.path[0].u < 0.1f && s.hole.cup.u > 0.8f, "%s: tee %.2f, cup %.2f", what, s.hole.path[0].u, s.hole.cup.u);
  CHECK(p.bg(s, s.hole.cup) == k565Green, "%s: green outline under the cup %04X", what, p.bg(s, s.hole.cup));
  // The tee box: 4 by 5 px of tee green round the start of the line.
  const CamPx tee = cam_hole_px(s.area, s.hole.path[0]);
  CHECK(p.hc.get(cam_round(tee.x) + 2, cam_round(tee.y) - s.area.y + 2) == k565Tee, "%s: tee box", what);
  // An eagle's band is gold.
  if (w >= 128) {
    draw_holecam(p.fc, s, p.hole.data(), p.green.data(), s.tl.duration - 0.1f, kOrange);
    CHECK(p.at(30, h - 14) == k565BandGold, "%s: band line %04X", what, p.at(30, h - 14));
  }
}

// Every real hole, and generated holes of each par, for 1 (an ace) to 8.
static void test_counts() {
  const int sizes[2][2] = {{128, 64}, {64, 64}};
  long scenes = 0;
  int curls = 0, curl_chances = 0, wasted = 0;
  for (const auto &sz : sizes) {
    const int w = sz[0], h = sz[1];
    for (int strokes = 1; strokes <= 8; strokes++) {
      for (size_t ci = 0; ci < kCourseCount; ci++) {
        const PackedCourse &c = kCourses[ci];
        for (int hi = 0; hi < c.hole_count; hi++) {
          const PackedHole &ph = c.holes[hi];
          CHECK(ph.line_count <= ShotHole::kMaxPath, "%s %d: %d line points", c.key, ph.number, ph.line_count);
          char what[80];
          std::snprintf(what, sizeof what, "%s %d par %d, %d strokes, %dx%d", c.key, ph.number, ph.par, strokes, w, h);
          const CamScene s = cam_scene(c, ph, 400, strokes, 1000u + hi, w, h);
          Painted p(s, w, h);
          check_plan(s, strokes, p, what);
          check_ball(s, what);
          scenes++;
        }
      }
      for (uint32_t seed = 0; seed < 30; seed++)
        for (int par = 3; par <= 5; par++) {
          char what[80];
          std::snprintf(what, sizeof what, "generated par %d seed %u, %d strokes, %dx%d", par, seed, strokes, w, h);
          const uint16_t yards = static_cast<uint16_t>(par == 3 ? 130 + seed * 3 : (par == 4 ? 420 : 560));
          const CamScene s = cam_scene(gen_hole(static_cast<uint8_t>(1 + seed % 18), par, yards, seed), strokes, seed, w, h);
          Painted p(s, w, h);
          check_plan(s, strokes, p, what);
          check_ball(s, what);
          scenes++;
          if (s.plan.putts >= 2) {
            curl_chances++;
            if (s.plan.shots[s.plan.count - 2].kind == ShotKind::CURL) curls++;
          }
          for (int i = 0; i < s.plan.count; i++) wasted += s.plan.shots[i].wasted;
        }
    }
  }
  // A curl now and then, not every time (30% asked for).
  CHECK(curls * 100 > curl_chances * 15 && curls * 100 < curl_chances * 45, "%d curls in %d chances", curls, curl_chances);
  CHECK(wasted > 0, "no wasted shots");
  std::printf("  %ld scenes, %d curls in %d chances, %d wasted shots\n", scenes, curls, curl_chances, wasted);

  // Too few or too many strokes plan nothing, and the replay is just the
  // intro and the result.
  const ShotHole sh = shot_hole(gen_hole(1, 4, 400, 1));
  CHECK(plan_shots(sh, 0, 1).count == 0 && plan_shots(sh, 13, 1).count == 0 && plan_shots(sh, 12, 1).count == 12,
        "0 and 13 strokes plan nothing, 12 plans 12");
  const CamScene none = cam_scene(sh, 0, 1, 128, 64);
  CHECK(none.tl.count == 2 && !cam_ball(none.hole, none.plan, none.tl, none.area, 0.5f).visible, "no strokes, no ball");
}

// The same hole, score and seed always give the same shots.
static void test_deterministic() {
  const ShotHole h = shot_hole(gen_hole(11, 4, 437, kRsmSeed));
  int differ = 0;
  for (uint32_t seed = 0; seed < 20; seed++) {
    const ShotPlan a = plan_shots(h, 6, seed), b = plan_shots(h, 6, seed);
    bool same = a.count == b.count && a.putts == b.putts;
    for (int i = 0; same && i < a.count; i++)
      same = a.shots[i].kind == b.shots[i].kind && same_point(a.shots[i].from, b.shots[i].from) &&
             same_point(a.shots[i].to, b.shots[i].to) && a.shots[i].holed == b.shots[i].holed;
    CHECK(same, "seed %u gave two plans", seed);
    const ShotPlan c = plan_shots(h, 6, seed + 1);
    if (!same_point(a.shots[1].to, c.shots[1].to)) differ++;
  }
  CHECK(differ >= 15, "only %d of 20 seeds moved the second shot", differ);
  // Painting twice gives the same pixels.
  const CamScene s = cam_scene(gen_hole(11, 4, 437, kRsmSeed), 3, 4, 128, 64);
  Painted p1(s, 128, 64), p2(s, 128, 64);
  CHECK(p1.hole == p2.hole, "the hole paints the same twice");
}

// The planner reads the drawing through hole_px_lie and green_px_lie; every
// painted pixel has to be what those say, or a ball planned for the
// fairway could be drawn in a bunker.
static Lie lie_of(uint16_t c) {
  switch (c) {
    case k565Fairway: case k565Fairway2: return Lie::FAIRWAY;
    case k565Fringe: return Lie::FRINGE;
    case k565Green: case k565Green2: return Lie::GREEN;
    case k565Sand: case k565Sand2: return Lie::SAND;
    case 0x11D6: case 0x335C: return Lie::WATER;  // (16, 56, 176): 2, 14, 22; (50, 104, 226): 6, 26, 28
    case k565Tee: return Lie::TEE;
    case 0x0305: case 0x2CA7: return Lie::TREE;   // (0, 96, 40): 0, 24, 5; (40, 150, 60): 5, 37, 7
    default: return Lie::ROUGH;
  }
}

static void check_lies(const CamScene &s, const char *what) {
  Painted p(s, s.area.w, 64);
  int bad = 0, bad_green = 0;
  for (int y = 0; y < s.area.h; y++)
    for (int x = 0; x < s.area.w; x++) {
      if (lie_of(p.hc.get(x, y)) != hole_px_lie(s.hole, x, y) && bad++ == 0)
        std::printf("  %s: hole pixel (%d, %d) painted %04X\n", what, x, y, p.hc.get(x, y));
      if (lie_of(p.gc.get(x, y)) != green_px_lie(s.hole, x, y) && bad_green++ == 0)
        std::printf("  %s: close-up pixel (%d, %d) painted %04X\n", what, x, y, p.gc.get(x, y));
    }
  CHECK(bad == 0 && bad_green == 0, "%s: %d hole and %d close-up pixels differ from the planner's", what, bad, bad_green);
}

static void test_lies() {
  for (int w : {128, 64}) {
    for (size_t ci = 0; ci < kCourseCount; ci++)
      for (int hi = 0; hi < kCourses[ci].hole_count; hi++) {
        char what[64];
        std::snprintf(what, sizeof what, "%s %d at %d wide", kCourses[ci].key, kCourses[ci].holes[hi].number, w);
        check_lies(cam_scene(kCourses[ci], kCourses[ci].holes[hi], 400, 4, 1, w, 64), what);
      }
    for (uint32_t seed = 0; seed < 12; seed++)
      for (int par = 3; par <= 5; par++) {
        char what[64];
        std::snprintf(what, sizeof what, "generated par %d seed %u at %d wide", par, seed, w);
        check_lies(cam_scene(gen_hole(1 + seed, par, par == 3 ? 140 : 450, seed), 4, 1, w, 64), what);
      }
  }
}

// A curl: up to the rim, round it 3.5 px out on two panels (the 2 px cup
// plus 1.5), and away to where the putt stopped; then the last putt drops.
static void test_curl() {
  int seen = 0;
  for (uint32_t seed = 0; seed < 60 && seen < 3; seed++) {
    const CamScene s = cam_scene(gen_hole(11, 4, 437, kRsmSeed), 6, seed, 128, 64);
    if (s.plan.putts < 2 || s.plan.shots[s.plan.count - 2].kind != ShotKind::CURL) continue;
    seen++;
    const int ci = s.plan.count - 2;
    CHECK(!s.plan.shots[ci].holed && s.plan.shots[ci + 1].holed, "seed %u: the curl stays out, the next drops", seed);
    int seg = -1;
    for (int i = 0; i < s.tl.count; i++)
      if (s.tl.seg[i].kind == CamSeg::CURL) seg = i;
    CHECK(seg >= 0 && std::fabs(s.tl.seg[seg].t1 - s.tl.seg[seg].t0 - 2.6f) < 1e-4f, "seed %u: a 2.6 s curl", seed);
    if (seg < 0) continue;
    const float t0 = s.tl.seg[seg].t0;
    const CamPx cup{0.68f * 128, 8 + 28.0f};
    for (float k : {0.55f, 0.65f, 0.75f}) {
      const CamBall b = cam_ball(s.hole, s.plan, s.tl, s.area, t0 + k * 2.6f);
      const float d = std::sqrt((b.x - cup.x) * (b.x - cup.x) + (b.y - cup.y) * (b.y - cup.y));
      CHECK(std::fabs(d - 3.5f) < 1e-3f, "seed %u: %.2f px from the cup at k %.2f", seed, d, k);
    }
    const CamBall end = cam_ball(s.hole, s.plan, s.tl, s.area, s.tl.seg[seg].t1 - 1e-4f);
    const CamPx stop = cam_green_px(s.area, s.hole, s.plan.shots[ci].to);
    CHECK(std::fabs(end.x - stop.x) < 0.05f && std::fabs(end.y - stop.y) < 0.05f, "seed %u: the curl ends where it stopped",
          seed);
  }
  CHECK(seen == 3, "only %d curls in 60 seeds", seen);
}

// The club through a swing, at the mockup's key points.
static void test_swing() {
  CHECK(swing_angle(0.0f, false) == 78, "address");
  CHECK(std::fabs(swing_angle(0.31f, false) - 146.5f) < 1e-3f, "half way up: 78 + 137 * 0.5");
  CHECK(swing_angle(0.5f, false) == 215, "the top");
  CHECK(std::fabs(swing_angle(0.56f, false) - 146.5f) < 1e-3f, "half way down: 215 - 137 * 0.5");
  CHECK(std::fabs(swing_angle(0.62f, false) - 78) < 1e-3f, "impact back at address");
  CHECK(std::fabs(swing_angle(0.72f, false) - (78 - 193 * 0.75f)) < 1e-3f, "through: ease out of half is 0.75");
  CHECK(swing_angle(0.9f, false) == -115, "the finish");
  CHECK(swing_angle(0.0f, true) == 90 && swing_angle(0.4f, true) == 106, "putt back");
  CHECK(std::fabs(swing_angle(0.51f, true) - 89) < 1e-3f && swing_angle(0.8f, true) == 72, "putt through");
}

// A whole recorded round, every hole.
static void test_rounds() {
  for (int i = 0; i < 18; i++) {
    char what[64];
    std::snprintf(what, sizeof what, "Valimaki R4 hole %d", i + 1);
    const CamScene s = cam_scene(gen_hole(i + 1, kRsmPar[i], kRsmYards[i], kRsmSeed), kValimakiR4[i], 4, 128, 64);
    Painted p(s, 128, 64);
    check_plan(s, kValimakiR4[i], p, what);
    check_ball(s, what);
  }
  const PackedCourse *c = find_course("augusta");
  if (!c) return;
  for (int i = 0; i < 18; i++) {
    char what[64];
    std::snprintf(what, sizeof what, "Spieth R4 hole %d", i + 1);
    const PackedHole *ph = find_hole(*c, i + 1);
    if (!ph) continue;
    const CamScene s = cam_scene(*c, *ph, kMastersYards[i], kSpiethR4[i], 13, 64, 64);
    Painted p(s, 64, 64);
    check_plan(s, kSpiethR4[i], p, what);
    check_ball(s, what);
  }
}

// Painting in pieces (cam_paint_step, a few rows a loop pass on the panel)
// gives the same two pictures as one paint_hole and one paint_green, pixel
// for pixel, whatever the piece size; and it takes the number of calls the
// row counts say.
static void check_steps(const CamScene &s, const char *what) {
  const int n = s.area.w * s.area.h;
  std::vector<uint16_t> whole_h(n, 0x5555), whole_g(n, 0x5555);
  CamCanvas wh{whole_h.data(), s.area.w, s.area.h, 0}, wg{whole_g.data(), s.area.w, s.area.h, 0};
  paint_hole(wh, s.hole);
  paint_green(wg, s.hole, s.area);
  for (int rows : {1, 7, 8, s.area.h, 1000}) {
    std::vector<uint16_t> ph(n, 0x5555), pg(n, 0x5555);
    CamCanvas hc{ph.data(), s.area.w, s.area.h, 0}, gc{pg.data(), s.area.w, s.area.h, 0};
    int step = 0, calls = 0;
    while (!cam_paint_step(hc, gc, s, step, rows) && calls < 10000) calls++;
    calls++;
    // Hole rows, then green rows, each a ceiling of h / rows calls, then the
    // outlines in the call that returns true.
    const int r = rows < s.area.h ? rows : s.area.h;
    const int want = 2 * ((s.area.h + r - 1) / r) + 1;
    CHECK(calls == want, "%s rows %d: %d calls, want %d", what, rows, calls, want);
    int diff_h = 0, diff_g = 0;
    for (int i = 0; i < n; i++) {
      diff_h += ph[i] != whole_h[i];
      diff_g += pg[i] != whole_g[i];
    }
    CHECK(diff_h == 0, "%s rows %d: %d hole pixels differ from one paint", what, rows, diff_h);
    CHECK(diff_g == 0, "%s rows %d: %d green pixels differ from one paint", what, rows, diff_g);
    // Done stays done and paints nothing more.
    const std::vector<uint16_t> before = ph;
    CHECK(cam_paint_step(hc, gc, s, step, rows), "%s rows %d: still done", what, rows);
    CHECK(ph == before, "%s rows %d: a call after done changed the hole", what, rows);
  }
  // Rows past the area and below zero are clipped, not written.
  std::vector<uint16_t> ph(n, 0x5555);
  CamCanvas hc{ph.data(), s.area.w, s.area.h, 0};
  paint_hole_rows(hc, s.hole, -5, 0);
  paint_hole_rows(hc, s.hole, s.area.h, s.area.h + 5);
  int touched = 0;
  for (int i = 0; i < n; i++) touched += ph[i] != 0x5555;
  CHECK(touched == 0, "%s: rows outside the area painted %d pixels", what, touched);
}

static void test_paint_steps() {
  char what[64];
  for (int w : {128, 64}) {
    std::snprintf(what, sizeof what, "Valimaki 11 at %d wide", w);
    check_steps(cam_scene(gen_hole(11, 4, 437, kRsmSeed), 3, 4, w, 64), what);
    const PackedCourse *c = find_course("augusta");
    CHECK(c != nullptr, "augusta is packed");
    if (!c) continue;
    const PackedHole *ph = find_hole(*c, 13);
    CHECK(ph != nullptr, "augusta has a 13th");
    if (!ph) continue;
    std::snprintf(what, sizeof what, "Augusta 13 at %d wide", w);
    check_steps(cam_scene(*c, *ph, kMastersYards[12], 3, 13, w, 64), what);
    // An island green (generated water all round) and a stream, if packed.
    std::snprintf(what, sizeof what, "Augusta 12 at %d wide", w);
    if (const PackedHole *p12 = find_hole(*c, 12)) check_steps(cam_scene(*c, *p12, kMastersYards[11], 3, 12, w, 64), what);
    // The green with the most bunker outlines round it, the slowest close-up
    // on the panel.
    const PackedCourse *saw = find_course("tpc_sawgrass");
    CHECK(saw != nullptr, "tpc_sawgrass is packed");
    if (!saw) continue;
    std::snprintf(what, sizeof what, "Sawgrass 14 at %d wide", w);
    if (const PackedHole *p14 = find_hole(*saw, 14)) check_steps(cam_scene(*saw, *p14, 481, 5, 14, w, 64), what);
  }
}

int main() {
  test_swing();
  test_paint_steps();
  test_valimaki_birdie(128, 64);
  test_valimaki_birdie(64, 64);
  test_spieth_eagle(128, 64);
  test_spieth_eagle(64, 64);
  // A 256 x 64 and a 128 x 128 screen: the hole the whole screen under
  // the header, the close-up with the green its 128 x 64 width.
  test_valimaki_birdie(256, 64);
  test_valimaki_birdie(128, 128);
  test_spieth_eagle(256, 64);
  test_spieth_eagle(128, 128);
  test_rounds();
  test_curl();
  test_lies();
  test_deterministic();
  test_counts();
  // The tables these files keep in flash, and what one replay holds in RAM.
  // Tables local to a function (paint order 25 B, lie order 10 B, fringe
  // radii 12 B) aren't reachable from here.
  const size_t tables = sizeof(kGolferBody) + sizeof(kCamTrail) + sizeof(kShotPxMargins) + sizeof(kShotGreenMargins) +
                        sizeof(kShotGreenPxMargins);
  std::printf("  static tables: golfer %zu B, trail %zu B, search margins %zu B, %zu B in all; per replay: ShotHole %zu B, "
              "ShotPlan %zu B, CamTimeline %zu B, CamScene %zu B\n",
              sizeof(kGolferBody), sizeof(kCamTrail),
              sizeof(kShotPxMargins) + sizeof(kShotGreenMargins) + sizeof(kShotGreenPxMargins), tables, sizeof(ShotHole),
              sizeof(ShotPlan), sizeof(CamTimeline), sizeof(CamScene));
  std::printf("golf hole cam: %ld checks, %ld failures\n", checks, failures);
  return failures ? 1 : 0;
}
