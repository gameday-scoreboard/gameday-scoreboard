// Host tests for the Weather page's big picture look
// (components/gameday/weather_big.h) at each screen size, in every kind of
// weather, by day and after dark. Build with `make` in tests/.
//
//   ./build/test_weather_big --ppm <dir>   also saves each frame as a .ppm
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "weather_big.h"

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

#define CHECK_AT(cond, what)                                                   \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s (%s)\n", __FILE__, __LINE__, #cond, what);        \
    }                                                                          \
  } while (0)

struct Size {
  int w, h;
};
static const Size kSizes[4] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};

static const WxIcon kIcons[8] = {WxIcon::SUN,  WxIcon::MOON, WxIcon::PART, WxIcon::CLOUD,
                                 WxIcon::FOG,  WxIcon::RAIN, WxIcon::SNOW, WxIcon::STORM};
static const char *const kNames[8] = {"clear", "clear-night", "some-clouds", "cloudy",
                                      "fog",   "rain",        "snow",        "storms"};

// A buffer two screens wide, so a frame narrower than its stride shows any
// pixel drawn past its right edge.
static uint16_t g_px[512 * 128];

static F1Frame frame(const Size &s, uint16_t fill, int stride = 0) {
  F1Frame f;
  f.w = s.w;
  f.h = s.h;
  f.px = g_px;
  f.stride = stride;
  for (auto &p : g_px)
    p = fill;
  return f;
}

static uint32_t at(const F1Frame &f, int x, int y) { return wxs_get(f, x, y); }

// A colour as the panel shows it: through RGB565 and back.
static uint32_t wxs_get_565(uint16_t p) {
  F1Frame f;
  f.w = f.h = 1;
  f.px = &p;
  return wxs_get(f, 0, 0);
}

static void save_ppm(const char *dir, const char *name, const F1Frame &f) {
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
  FILE *fp = fopen(path, "wb");
  if (fp == nullptr) {
    printf("can't write %s\n", path);
    failures++;
    return;
  }
  fprintf(fp, "P6\n%d %d\n255\n", f.w, f.h);
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++) {
      const uint32_t c = at(f, x, y);
      const unsigned char rgb[3] = {(unsigned char) (c >> 16), (unsigned char) (c >> 8), (unsigned char) c};
      fwrite(rgb, 1, 3, fp);
    }
  fclose(fp);
}

static int brightness(uint32_t rgb) { return (int) ((rgb >> 16 & 0xFF) + (rgb >> 8 & 0xFF) + (rgb & 0xFF)); }

static bool same(const F1Frame &a, const uint16_t *b) {
  const int stride = a.stride ? a.stride : a.w;
  for (int y = 0; y < a.h; y++)
    for (int x = 0; x < a.w; x++)
      if (a.px[y * stride + x] != b[y * stride + x])
        return false;
  return true;
}

static int count(const F1Frame &f, bool (*is)(uint32_t)) {
  int n = 0;
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++)
      n += is(at(f, x, y));
  return n;
}
static bool is_gold(uint32_t c) { return (c >> 16 & 0xFF) >= 0xF0 && (c >> 8 & 0xFF) >= 0xA0 && (c & 0xFF) < 0x80; }
// A drop's brightest pixel: bluer than any cloud's underside (some clouds'
// is the bluest, 0x5C76A5, 73 more blue than red).
static bool is_drop(uint32_t c) { return (c & 0xFF) > (c >> 16 & 0xFF) + 100; }
static bool is_flake(uint32_t c) { return c == wxs_get_565(f1_565(kWxbFlake)); }
static bool is_mist(uint32_t c) { return c == wxs_get_565(f1_565(kWxbMist)); }
static bool is_lit(uint32_t c) { return c != 0; }

// ---- Every picture at every size -------------------------------------------

static const uint32_t kTimes[] = {0, 1234, 3100, 3800, 7999, 60000, 3600000, 259200000u, 0xFFFFFFFFu};

static void test_every_pixel() {
  static uint16_t first[512 * 128];
  char what[64];
  for (const Size &s : kSizes)
    for (int i = 0; i < 8; i++)
      for (int night = 0; night < 2; night++)
        for (uint32_t ms : kTimes) {
          snprintf(what, sizeof(what), "%s%s %dx%d at %u ms", kNames[i], night ? " after dark" : "", s.w, s.h,
                   (unsigned) ms);
          // The same frame over a black buffer and over a white one: every
          // pixel drawn, none left from the frame before.
          F1Frame f = frame(s, 0x0000);
          f.nt = 5;
          wx_big(f, kIcons[i], night, ms);
          CHECK_AT(f.nt == 0, what);
          memcpy(first, g_px, sizeof(g_px));
          f = frame(s, 0xFFFF);
          wx_big(f, kIcons[i], night, ms);
          CHECK_AT(same(f, first), what);

          // Drawn the left half of a canvas twice as wide: nothing past its
          // edge or under its last row.
          f = frame(s, 0x1234, s.w * 2);
          wx_big(f, kIcons[i], night, ms);
          bool inside = true;
          for (int y = 0; y < 128; y++)
            for (int x = 0; x < s.w * 2; x++)
              if (x >= s.w || y >= s.h)
                inside = inside && g_px[y * s.w * 2 + x] == 0x1234;
          CHECK_AT(inside, what);

          // Black everywhere outside the picture's box (and the rays' and
          // glow's 2 pixels past its sides and top), so the page's text is
          // on black.
          f = frame(s, 0x0000);
          wx_big(f, kIcons[i], night, ms);
          const WxbBox b = wx_big_box(f);
          int stray = 0, lit = 0;
          for (int y = 0; y < s.h; y++)
            for (int x = 0; x < s.w; x++) {
              const bool in = x >= b.x - kWxbSpill && x < b.x + b.s + kWxbSpill && y >= b.y - kWxbSpill &&
                              y < b.y + b.s;
              stray += !in && at(f, x, y) != 0;
              lit += in && at(f, x, y) != 0;
            }
          CHECK_AT(stray == 0, what);
          // And there is a picture: a fifth of the box or more lit.
          CHECK_AT(lit * 5 >= b.s * b.s, what);
        }
}

// The boxes: the mockup's places, a row or more above the line on every size
// and above the hour columns on the square (the sky look's, from row 93),
// and clear of the text to the right of the picture (from x 62 on 64 tall,
// 36 on 64x64).
static void test_boxes() {
  const int kBox[4][3] = {{0, 0, 34}, {1, 0, 54}, {1, 0, 54}, {38, 0, 52}};
  for (int k = 0; k < 4; k++) {
    F1Frame f = frame(kSizes[k], 0);
    const WxbBox b = wx_big_box(f);
    CHECK(b.x == kBox[k][0] && b.y == kBox[k][1] && b.s == kBox[k][2]);
    CHECK(wx_big_line_top(f) == kSizes[k].h - 9);
    const int floor = kSizes[k].h >= 128 ? 93 : wx_big_line_top(f);
    CHECK(b.y + b.s < floor);
    if (kSizes[k].h < 128)
      CHECK(b.x + b.s + kWxbSpill <= (kSizes[k].w <= 64 ? 36 : 62));
  }
}

// What each picture has in it, on a 128x64 screen and the others: the sun's
// gold only where the sun is out, the moon and stars after dark, rain only
// in the rain and the storm, flakes only in the snow, the bolt only in the
// storm, fog only in the fog.
static void test_what_is_drawn() {
  for (const Size &s : kSizes) {
    F1Frame f = frame(s, 0);
    const WxbBox b = wx_big_box(f);
    char what[64];
    for (int night = 0; night < 2; night++)
      for (int i = 0; i < 8; i++) {
        const WxIcon icon = kIcons[i];
        snprintf(what, sizeof(what), "%s%s %dx%d", kNames[i], night ? " after dark" : "", s.w, s.h);
        // Between flashes, then in one
        wx_big(f, icon, night, 1000);
        const bool sun = (icon == WxIcon::SUN || icon == WxIcon::PART) && !night;
        const int gold = count(f, is_gold);
        if (icon == WxIcon::STORM)
          CHECK_AT(gold > 8, what);  // the bolt
        else if (sun)
          CHECK_AT(gold > b.s * b.s / 40, what);
        else
          CHECK_AT(gold == 0, what);
        const bool wet = icon == WxIcon::RAIN || icon == WxIcon::STORM;
        CHECK_AT(wet ? count(f, is_drop) >= 4 : count(f, is_drop) == 0, what);
        // The flakes and plus signs: some at every moment.
        int flakes = 0;
        for (int t = 0; t < 10; t++) {
          wx_big(f, icon, night, 1000 + t * 200);
          flakes = count(f, is_flake) > flakes ? count(f, is_flake) : flakes;
        }
        CHECK_AT(icon == WxIcon::SNOW ? flakes >= 4 : flakes == 0, what);
        wx_big(f, icon, night, 1000);
        int mist_rows = 0;
        for (int y = b.y; y < b.y + b.s; y++) {
          int n = 0;
          for (int x = b.x; x < b.x + b.s; x++)
            n += is_mist(at(f, x, y));
          mist_rows += n > b.s / 2;
        }
        CHECK_AT(icon == WxIcon::FOG ? mist_rows >= 3 : mist_rows == 0, what);
      }

    // The sun: its pale core in the middle of the box on a clear day; on a
    // clear night (MOON, or SUN after dark) the moon is there instead: lit
    // on its left, dark where the bite is.
    wx_big(f, WxIcon::SUN, false, 0);
    const int cx = b.x + wxs_round(0.5f * b.s), cy = b.y + wxs_round(0.5f * b.s);
    CHECK(at(f, cx, cy) == wxs_get_565(f1_565(0xFFFABE)));
    static uint16_t moon[512 * 128];
    wx_big(f, WxIcon::MOON, false, 0);
    memcpy(moon, g_px, sizeof(moon));
    const int my = b.y + wxs_round(0.48f * b.s), mr = wxs_round(0.27f * b.s);
    const uint32_t lit = at(f, cx - mr / 2, my), bite = at(f, cx + mr / 2, my - mr / 4);
    CHECK((lit >> 16 & 0xFF) > 200 && (lit >> 8 & 0xFF) > 200);
    CHECK(brightness(bite) < 3 * 80);
    wx_big(f, WxIcon::SUN, true, 0);
    CHECK(same(f, moon));
    // Stars round the moon: lit pixels well away from it.
    int stars = 0;
    for (int y = b.y; y < b.y + b.s; y++)
      for (int x = b.x; x < b.x + b.s; x++)
        stars += (abs(x - cx) > mr + 4 || abs(y - my) > mr + 4) && is_lit(at(f, x, y));
    CHECK(stars >= 3);

    // Some clouds after dark: the moon behind the cloud, no sun.
    wx_big(f, WxIcon::PART, true, 0);
    CHECK(count(f, is_gold) == 0);
    const uint32_t m = at(f, b.x + wxs_round(0.62f * b.s) - wxs_round(0.22f * b.s) / 2, b.y + wxs_round(0.3f * b.s));
    CHECK((m >> 16 & 0xFF) > 180);
    // Only some clouds changes after dark: the rest look the same by night.
    static uint16_t day[512 * 128];
    for (WxIcon icon : {WxIcon::CLOUD, WxIcon::FOG, WxIcon::RAIN, WxIcon::SNOW, WxIcon::STORM}) {
      wx_big(f, icon, false, 500);
      memcpy(day, g_px, sizeof(day));
      wx_big(f, icon, true, 500);
      CHECK(same(f, day));
    }
  }
}

// The storm's bolt is gold, and white hot in the sky look's flashes: 3.0 to
// 3.4 s and 3.72 to 4.12 s of every 8 s, when the cloud lights up too.
static void test_storm() {
  auto white_hot = [](uint32_t c) { return c == wxs_get_565(f1_565(0xFFF0A0)); };
  auto dull_gold = [](uint32_t c) { return c == wxs_get_565(f1_565(0xE8A800)); };
  for (const Size &s : kSizes) {
    F1Frame f = frame(s, 0);
    for (uint32_t ms : {3000u, 3399u, 3720u, 4119u, 11000u}) {
      wx_big(f, WxIcon::STORM, false, ms);
      CHECK(count(f, +white_hot) > 4);
      CHECK(count(f, +dull_gold) == 0);
    }
    for (uint32_t ms : {0u, 2999u, 3400u, 3719u, 4120u, 7999u}) {
      wx_big(f, WxIcon::STORM, false, ms);
      CHECK(count(f, +white_hot) == 0);
      CHECK(count(f, +dull_gold) > 4);
    }
    wx_big(f, WxIcon::STORM, false, 2900);
    long dark = 0, lit = 0;
    for (int y = 0; y < s.h; y++)
      for (int x = 0; x < s.w; x++)
        dark += brightness(at(f, x, y));
    wx_big(f, WxIcon::STORM, false, 3100);
    for (int y = 0; y < s.h; y++)
      for (int x = 0; x < s.w; x++)
        lit += brightness(at(f, x, y));
    CHECK(lit > dark + dark / 4);
  }
}

// Every picture moves: from any moment, one of the page's frames (5 a
// second) in the next 2 seconds differs from it. The clouds bob a pixel every
// second or so, and the stars twinkle slowly, so a second can go by with
// nothing new.
static void test_moving() {
  static uint16_t a[512 * 128];
  char what[64];
  for (const Size &s : kSizes)
    for (int i = 0; i < 8; i++)
      for (int night = 0; night < 2; night++)
        for (uint32_t ms : {0u, 1500u, 3000u, 4500u, 10000u, 59000u}) {
          snprintf(what, sizeof(what), "%s%s %dx%d from %u ms", kNames[i], night ? " after dark" : "", s.w, s.h,
                   (unsigned) ms);
          F1Frame f = frame(s, 0);
          wx_big(f, kIcons[i], night, ms);
          memcpy(a, g_px, sizeof(a));
          bool moved = false;
          for (uint32_t t = 200; t <= 2000 && !moved; t += 200) {
            wx_big(f, kIcons[i], night, ms + t);
            moved = !same(f, a);
          }
          CHECK_AT(moved, what);
        }
  // The cloud with some clouds sways a pixel side to side, as the mockup's
  // does: right, back, left and back over 6 seconds.
  F1Frame f = frame(kSizes[1], 0);
  const WxbBox b = wx_big_box(f);
  auto cloud_left = [&](uint32_t ms) {
    wx_big(f, WxIcon::PART, false, ms);
    // The cloud's bottom row: its first lit pixel from the left.
    const int y = b.y + wxs_round(0.36f * b.s) + wxs_round(wxs_round(0.86f * b.s) * 0.62f) - 3;
    for (int x = 0; x < f.w; x++)
      if (at(f, x, y) != 0)
        return x;
    return -1;
  };
  const int x0 = cloud_left(0);
  CHECK(x0 >= 0 && x0 <= b.x + 2);
  CHECK(cloud_left(1500) == x0 + 1);
  CHECK(cloud_left(4500) == x0 - 1 || (x0 == 0 && cloud_left(4500) == 0));
  CHECK(cloud_left(6000) == x0);
  // Rain falls: a tenth of a second later, a drop is a few rows under where
  // one was (and a little to the left, as it slants) far more often than
  // above.
  f = frame(kSizes[1], 0);
  static uint16_t before[512 * 128];
  int down = 0, up = 0;
  for (uint32_t ms = 0; ms < 4000; ms += 200) {
    wx_big(f, WxIcon::RAIN, false, ms);
    memcpy(before, g_px, sizeof(before));
    wx_big(f, WxIcon::RAIN, false, ms + 100);
    for (int y = 0; y < f.h; y++)
      for (int x = 0; x < f.w; x++) {
        if (!is_drop(wxs_get_565(before[y * f.w + x])))
          continue;
        bool below = false, above = false;
        for (int d = 1; d <= 6; d++)
          for (int k = 0; k <= 2; k++) {
            below = below || (y + d < f.h && x - k >= 0 && is_drop(at(f, x - k, y + d)));
            above = above || (y - d >= 0 && x + k < f.w && is_drop(at(f, x + k, y - d)));
          }
        down += below;
        up += above;
      }
  }
  CHECK(down > 50 && down > 3 * up);
}

// Something that isn't an icon (a value past the last) draws as cloudy.
static void test_unknown_icon() {
  static uint16_t cloudy[512 * 128];
  F1Frame f = frame(kSizes[1], 0);
  wx_big(f, WxIcon::CLOUD, false, 500);
  memcpy(cloudy, g_px, sizeof(cloudy));
  wx_big(f, (WxIcon) 200, false, 500);
  CHECK(same(f, cloudy));
  // No pixels, no screen: nothing drawn, nothing read.
  F1Frame none;
  none.px = nullptr;
  none.nt = 3;
  wx_big(none, WxIcon::SUN, false, 0);
  CHECK(none.nt == 0);
}

static void dump(const char *dir) {
  char name[96];
  for (const Size &s : kSizes)
    for (int i = 0; i < 8; i++)
      for (int night = 0; night < 2; night++) {
        if (night && kIcons[i] != WxIcon::PART)
          continue;
        // Every picture at the same moment, the storm between its flashes;
        // the storm in a flash as well.
        F1Frame f = frame(s, 0);
        if (kIcons[i] == WxIcon::STORM) {
          wx_big(f, kIcons[i], night, 3100);
          snprintf(name, sizeof(name), "%dx%d-storms-flash", s.w, s.h);
          save_ppm(dir, name, f);
        }
        wx_big(f, kIcons[i], night, 21000);
        snprintf(name, sizeof(name), "%dx%d-%s%s", s.w, s.h, kNames[i], night ? "-night" : "");
        save_ppm(dir, name, f);
      }
  // The moving frames: 5 a second for 8 seconds at 128x64, as the page redraws.
  for (int i = 0; i < 8; i++)
    for (int t = 0; t < 40; t++) {
      F1Frame f = frame(kSizes[1], 0);
      wx_big(f, kIcons[i], false, 20000 + t * 200);
      snprintf(name, sizeof(name), "move-%s-%02d", kNames[i], t);
      save_ppm(dir, name, f);
    }
}

int main(int argc, char **argv) {
  test_every_pixel();
  test_boxes();
  test_what_is_drawn();
  test_storm();
  test_moving();
  test_unknown_icon();
  if (argc == 3 && strcmp(argv[1], "--ppm") == 0)
    dump(argv[2]);
  printf("test_weather_big: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
