// Host tests for Fly the track (components/gameday/racing_fly.h): the F1
// page's scene that follows a car round the circuit from a camera car. A
// whole lap is drawn at each screen size the scenes run on and checked for
// the road under the camera, the car it follows, its words and its reads.
// Build with `make` in tests/.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

#include "f1_circuits.h"
#include "racing_big.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

#define CHECK_EQ(a, b)                                                         \
  do {                                                                         \
    checks++;                                                                  \
    auto va = (a);                                                             \
    auto vb = (b);                                                             \
    if (!(va == vb)) {                                                         \
      failures++;                                                              \
      std::ostringstream os;                                                   \
      os << va << " != " << vb;                                                \
      printf("FAIL %s:%d: %s: %s\n", __FILE__, __LINE__, #a, os.str().c_str()); \
    }                                                                          \
  } while (0)

constexpr uint16_t kGuard = 0xA5C3;  // a colour the page never draws, either side of the picture

// A race at lap 10 on a 90 second lap, the cars `gap_ms` apart, on Suzuka.
struct Page {
  F1Race r;
  F1Weekend w;
  F1Director d;
  F1PageState ps;
  F1PageIn in;
  F1Frame f;
  uint16_t mem[192 * 64 + 2 * 192]{};
  uint16_t *px;

  Page(int width, int height, uint8_t cars, int32_t gap_ms) {
    for (uint16_t &m : mem)
      m = kGuard;
    px = mem + 192;
    f.w = width;
    f.h = height;
    f.px = px;
    f1_begin(r, 1, F1Kind::RACE);
    r.state = F1State::IN;
    r.flag = F1Flag::GREEN;
    r.lap = 10;
    r.lap_ms = 1000;
    r.lap_len_ms = 90000;
    r.n = cars;
    for (uint8_t i = 0; i < cars; i++) {
      F1Car &c = r.car[i];
      c.id = 100 + i;
      c.order = c.place = i + 1;
      c.rgb = 0xFF0000u >> (8 * (i % 3));  // red, green, blue
      c.gap_ms = i == 0 ? -1 : gap_ms * i;
      c.laps = 9;
      c.stat_ms = 1000;
      snprintf(c.code, sizeof(c.code), "C%02u", (unsigned) i);
    }
    d.scene = F1Scene::FLY;
    in.race = &r;
    in.weekend = &w;
    in.dir = &d;
    in.outline = f1_circuit_outline(618);
    in.live = true;
    in.session = "RACE";
    in.now_ms = 1000;
  }
  F1Screen draw() { return f1_page_draw(f, in, ps); }
  uint16_t at(int x, int y) const { return px[y * f.w + x]; }
  int count(uint32_t rgb) const {
    int n = 0;
    for (int i = 0; i < f.w * f.h; i++)
      n += px[i] == f1_565(rgb);
    return n;
  }
  bool guarded() const {
    for (int i = 0; i < 192; i++)
      if (mem[i] != kGuard || px[f.w * f.h + i] != kGuard)
        return false;
    return true;
  }
  bool has(const char *s) const {
    for (uint8_t i = 0; i < f.nt; i++)
      if (strcmp(f.t[i].s, s) == 0)
        return true;
    return false;
  }
  // Every text on the screen, none over another
  bool tidy() const {
    for (uint8_t i = 0; i < f.nt; i++) {
      const F1Text &t = f.t[i];
      const int tw = f1_text_w(t.s, t.font), th = f1_cell_h(t.font);
      bool ok = t.x >= 0 && t.y >= 0 && t.x + tw <= f.w && t.y + th <= f.h;
      for (uint8_t j = 0; j < i && ok; j++) {
        const F1Text &u = f.t[j];
        ok = t.x + tw <= u.x || u.x + f1_text_w(u.s, u.font) <= t.x || t.y + th <= u.y ||
             u.y + f1_cell_h(u.font) <= t.y;
      }
      if (!ok) {
        printf("  %dx%d at %u ms: \"%s\" at %d,%d is off the screen or over another text\n", f.w, f.h,
               (unsigned) in.now_ms, t.s, t.x, t.y);
        return false;
      }
    }
    return true;
  }
};

static const int kSizes[3][2] = {{128, 64}, {64, 64}, {192, 64}};

// A lap, a frame every 66 ms of it: the camera stays on the road behind its
// car, nothing is drawn outside the picture and no word lands on another.
static void test_lap() {
  for (const auto &size : kSizes) {
    for (int follow : {-1, 3}) {
      Page p(size[0], size[1], 8, 4000);  // four seconds apart: nobody close enough to take the camera
      p.in.follow = follow;
      const int me = follow < 0 ? 0 : follow;
      const int w = size[0] > 128 ? 128 : size[0];  // three modules: the scene is the left two
      int road = 0, car = 0, frames = 0, untidy = 0, spill = 0, scene = 0;
      for (uint32_t t = 0; t < 90000; t += 66) {
        p.in.now_ms = 1000 + t;
        scene += p.draw() == F1Screen::SCENE;
        frames++;
        spill += !p.guarded();
        untidy += !p.tidy();
        // The camera car is on the racing line, so the road runs off the bottom of the picture
        bool under = false;
        for (int x = 0; x < w && !under; x++)
          under = p.at(x, size[1] - 1) == f1_565(kFlyRoad) || p.at(x, size[1] - 1) == f1_565(kF1White);  // or the line across it
        if (!under && getenv("FLY_DEBUG"))
          printf("  %dx%d follow %d: no road at %u ms\n", size[0], size[1], follow, (unsigned) t);
        road += under;
        // Its car, a block of its colour ahead: red for the leader, green for the fourth car
        const bool seen = p.count(f1_on_black(p.r.car[me].rgb)) >= 6;
        if (!seen && getenv("FLY_DEBUG"))
          printf("  %dx%d follow %d: car unseen at %u ms, frac %.4f\n", size[0], size[1], follow, (unsigned) t, p.ps.car[me].frac);
        car += seen;
      }
      CHECK_EQ(scene, frames);
      CHECK_EQ(spill, 0);
      CHECK_EQ(untidy, 0);
      CHECK_EQ(road, frames);
      CHECK_EQ(car, frames);
    }
  }
}

// The words: the lap and whose car it is, its place on two modules.
static void test_words() {
  Page p(128, 64, 8, 4000);
  p.draw();
  CHECK(p.has("L10"));
  CHECK(p.has("P1 C00"));
  p.in.follow = 3;
  p.draw();
  CHECK(p.has("P4 C03"));
  CHECK(p.has("+12.00"));  // three cars at four seconds each
  Page one(64, 64, 8, 4000);
  one.in.follow = 3;
  one.draw();
  CHECK(one.has("L10"));
  CHECK(one.has("4 C03"));
  CHECK(!one.has("+12.00"));
  // A followed driver who is out of the race: the leader's car
  p.r.car[3].out = true;
  p.draw();
  CHECK(p.has("P1 C00"));
}

// One module: under any flag, and late in the order, the place gives way
// before the words meet; a lapped driver's gap reads in laps.
static void test_tight() {
  const F1Flag flags[] = {F1Flag::GREEN, F1Flag::YELLOW, F1Flag::VSC, F1Flag::SC, F1Flag::RED, F1Flag::CHECKER};
  for (const auto &size : kSizes) {
    for (F1Flag flag : flags) {
      Page p(size[0], size[1], 14, 4000);
      p.r.flag = flag;
      p.in.follow = 11;
      p.draw();
      CHECK(p.tidy());
      CHECK(p.guarded());
    }
  }
  Page one(64, 64, 14, 4000);
  one.r.flag = F1Flag::VSC;
  one.in.follow = 11;
  one.draw();
  CHECK(one.has("C11") && !one.has("12 C11"));
  Page p(128, 64, 8, 4000);
  p.in.follow = 7;
  p.r.car[7].gap_ms = -1;
  p.r.car[7].down = 1;
  p.draw();
  CHECK(p.has("+1L"));
}

// A lap number that comes late: the cars slow toward the line and keep
// moving, they don't stop.
static void test_late_lap() {
  Page p(128, 64, 4, 4000);
  float was = -1;
  int stopped = 0, frames = 0;
  for (uint32_t t = 0; t < 150000; t += 66) {  // a lap and two thirds with no new lap number
    p.in.now_ms = 1000 + t;
    p.draw();
    float step = p.ps.car[0].frac - was;
    step -= std::floor(step + 0.5f);
    if (was >= 0 && t > 2000) {
      frames++;
      stopped += !(step > 0);
    }
    was = p.ps.car[0].frac;
  }
  CHECK(frames > 2000);
  CHECK_EQ(stopped, 0);
  CHECK(was > 0.97f && was < 1.0f);  // and it hasn't gone over the line by itself
  // at full speed until the last stretch of the lap, every lap
  CHECK(std::fabs(espn::detail::f1_lead(p.r, 1000 + 81000, true) - 0.9f) < 1e-5f);
  // the map's own estimate is as it was: held short of the line
  CHECK(std::fabs(espn::detail::f1_lead(p.r, p.in.now_ms) - 0.985f) < 1e-6f);
}

// A car right behind takes the camera, so both cars of the fight are ahead
// of it; four seconds back it doesn't.
static void test_chase() {
  Page apart(128, 64, 8, 4000);
  Page close(128, 64, 8, 700);
  for (uint32_t t = 0; t < 3000; t += 66) {
    apart.in.now_ms = close.in.now_ms = 31000 + t;
    apart.draw();
    close.draw();
  }
  CHECK(apart.count(f1_on_black(0x00FF00)) < 6);   // the second car is behind the camera, out of sight
  CHECK(close.count(f1_on_black(0x00FF00)) >= 6);  // the second car, green, is in the picture
  CHECK(close.count(f1_on_black(0xFF0000)) >= 2);  // and so is the leader it is chasing
  CHECK(close.has("C00") && close.has("C01"));
  // A car with no gap from ESPN (lapped, or just after a stop) is drawn a
  // second back whatever the truth: it doesn't get the camera
  Page lapped(128, 64, 2, 800);
  lapped.in.now_ms = 31000;
  lapped.r.car[1].gap_ms = -1;
  lapped.r.car[1].down = 1;
  lapped.draw();
  CHECK(!lapped.ps.fly_chase);
  CHECK(lapped.count(f1_on_black(0x00FF00)) < 6);
  // The camera moves back over a few frames, and holds its seat while the
  // gap wobbles round the edge
  Page p(128, 64, 2, 4000);
  for (uint32_t t = 0; t < 2000; t += 66) {
    p.in.now_ms = 31000 + t;
    p.draw();
  }
  CHECK(!p.ps.fly_chase && p.ps.fly_off == 0);
  p.r.car[1].gap_ms = 800;
  float was = 0, jump = 0;
  for (uint32_t t = 0; t < 5000; t += 66) {
    p.in.now_ms += 66;
    p.draw();
    jump = std::fmax(jump, p.ps.fly_off - was);
    was = p.ps.fly_off;
  }
  CHECK(p.ps.fly_chase);
  CHECK(std::fabs(p.ps.fly_off - 800.0f / 90000.0f) < 0.0005f);
  CHECK(jump > 0 && jump < 0.006f);  // it takes the seat 0.033 of a lap back, and never gets there in one frame
  p.r.car[1].gap_ms = 3500;   // 35 units: past where it takes the seat, inside where it gives it up
  for (uint32_t t = 0; t < 5000; t += 66) {
    p.in.now_ms += 66;
    p.draw();
  }
  CHECK(p.ps.fly_chase);
  p.r.car[1].gap_ms = 4500;
  for (uint32_t t = 0; t < 5000; t += 66) {
    p.in.now_ms += 66;
    p.draw();
  }
  CHECK(!p.ps.fly_chase && p.ps.fly_off < 0.0005f);
}

// A new read's gap moves a car over a few frames, not in one jump.
static void test_glide() {
  Page p(128, 64, 4, 4000);
  for (uint32_t t = 0; t < 2000; t += 66) {
    p.in.now_ms = 31000 + t;
    p.draw();
  }
  const float was = p.ps.car[1].frac;
  p.r.car[1].gap_ms = 1000;  // three seconds gained at once
  p.in.now_ms += 66;
  p.draw();
  const float step = p.ps.car[1].frac - was;
  CHECK(step > 0 && step < 0.01f);  // three seconds is 0.033 of this lap
  for (uint32_t t = 0; t < 4000; t += 66) {
    p.in.now_ms += 66;
    p.draw();
  }
  float gap = p.ps.car[0].frac - p.ps.car[1].frac;
  gap -= std::floor(gap);
  CHECK(std::fabs(gap - 1000.0f / 90000.0f) < 0.001f);
}

// Back on the screen after a moment or another scene's turn: the cars are
// where they are now from the first frame, with no fast forward.
static void test_back_up() {
  for (uint32_t away : {6000u, 15000u}) {
    Page p(128, 64, 4, 800);
    for (uint32_t t = 0; t < 2000; t += 66) {
      p.in.now_ms = 11000 + t;
      p.draw();
    }
    CHECK(p.ps.fly_chase);
    p.in.now_ms += away;
    p.draw();
    const float lead = espn::detail::f1_lead(p.r, p.in.now_ms, true);
    CHECK(std::fabs(p.ps.car[0].frac - lead) < 1e-5f);
    CHECK(std::fabs(p.ps.car[1].frac - (lead - 800.0f / 90000.0f)) < 1e-5f);
    CHECK(std::fabs(p.ps.fly_off - 800.0f / 90000.0f) < 1e-5f);
    const float was = p.ps.car[0].frac;
    p.in.now_ms += 66;
    p.draw();
    const float step = p.ps.car[0].frac - was;
    CHECK(step > 0 && step <= 66.0f / 90000.0f + 1e-6f);  // a frame's worth at most, no catching up
  }
}

// A safety car puts the yellow border round it, as on the other scenes.
static void test_caution() {
  Page p(128, 64, 8, 4000);
  p.r.flag = F1Flag::SC;
  p.draw();
  CHECK_EQ(p.at(0, 30), f1_565(kF1Yellow));
  CHECK_EQ(p.at(127, 30), f1_565(kF1Yellow));
}

// Its turn: in a race that runs, not in qualifying or on the grid, and its
// reads are every car's.
static void test_director() {
  Page p(128, 64, 8, 4000);
  CHECK(f1_scene_fits(p.r, F1Scene::FLY, -1));
  p.r.lap = 0;
  CHECK(!f1_scene_fits(p.r, F1Scene::FLY, -1));
  p.r.lap = 10;
  p.r.kind = F1Kind::QUALI;
  CHECK(!f1_scene_fits(p.r, F1Scene::FLY, -1));
  p.r.kind = F1Kind::RACE;
  p.r.flag = F1Flag::CHECKER;  // past the flag nothing moves
  CHECK(!f1_scene_fits(p.r, F1Scene::FLY, -1));
  CHECK(f1_scene_fits(p.r, F1Scene::TRACK, -1));
  p.r.flag = F1Flag::GREEN;
  const uint8_t fly = 1 << (uint8_t) F1Scene::FLY;
  p.d.scene = F1Scene::COUNT;
  f1_direct(p.d, p.r, fly, false, -1, 5000);
  CHECK(p.d.scene == F1Scene::FLY);
  f1_direct(p.d, p.r, fly, false, -1, 5000 + 10 * kF1SceneMs);
  CHECK(p.d.scene == F1Scene::FLY);  // the only scene picked stays
  // With the track map too they take turns
  const uint8_t two = fly | (1 << (uint8_t) F1Scene::TRACK);
  f1_direct(p.d, p.r, two, false, -1, 5000 + 11 * kF1SceneMs);
  CHECK(p.d.scene == F1Scene::TRACK);
  f1_direct(p.d, p.r, two, false, -1, 5000 + 12 * kF1SceneMs);
  CHECK(p.d.scene == F1Scene::FLY);
  uint32_t ids[kF1Cars];
  for (uint8_t i = 0; i < p.r.n; i++)
    p.r.car[i].stat_ms = 0;
  CHECK_EQ((int) f1_pick_reads(p.r, fly, -1, 50000, ids, kF1Cars), (int) p.r.n);
}

static void test_settings() {
  CHECK_EQ((int) f1_scenes_from("fly"), 16);
  CHECK_EQ((int) f1_scenes_from("fly,track"), 17);
  CHECK_EQ((int) f1_scenes_from("track,ribbon,battle,driver,fly"), (int) kF1AllScenes);
  char t[48];
  f1_scenes_text(kF1AllScenes, t, sizeof(t));
  CHECK(strcmp(t, "track,ribbon,battle,driver,fly") == 0);
  CHECK(strcmp(f1_scene_key(F1Scene::FLY), "fly") == 0);
  CHECK(strcmp(f1_scene_key(F1Scene::COUNT), "") == 0);
  // A panel saved before the scene: it joins all four, once, and no pick
  CHECK_EQ((int) f1_offer_fly(0x0F, 0), 0x1F);
  CHECK_EQ((int) f1_offer_fly(0x0F, 1), 0x0F);
  CHECK_EQ((int) f1_offer_fly(0x05, 0), 0x05);
  CHECK_EQ((int) f1_offer_fly(0x1F, 0), 0x1F);
}

int main() {
  test_lap();
  test_words();
  test_tight();
  test_late_lap();
  test_chase();
  test_glide();
  test_back_up();
  test_caution();
  test_director();
  test_settings();
  printf("test_racing_fly: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
