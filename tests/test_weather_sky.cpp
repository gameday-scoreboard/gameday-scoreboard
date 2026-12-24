// Host tests for the Weather page's sky look (components/gameday/weather_sky.h)
// at each screen size, in every kind of weather, by day and after dark.
// Build with `make` in tests/.
//
//   ./build/test_weather_sky --ppm <dir>   also saves each frame as a .ppm
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "weather_sky.h"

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

// WCAG 2 relative luminance and contrast, worked out from the sRGB formula
// (not from the code under test).
static double lum(uint32_t rgb) {
  auto ch = [](uint32_t v) {
    const double c = v / 255.0;
    return c <= 0.03928 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * ch(rgb >> 16 & 0xFF) + 0.7152 * ch(rgb >> 8 & 0xFF) + 0.0722 * ch(rgb & 0xFF);
}
static double contrast(uint32_t a, uint32_t b) {
  const double la = lum(a), lb = lum(b);
  return la > lb ? (la + 0.05) / (lb + 0.05) : (lb + 0.05) / (la + 0.05);
}
// A colour as the panel shows it: through RGB565 and back.
static uint32_t on_panel(uint32_t rgb) {
  uint16_t p = f1_565(rgb);
  F1Frame f;
  f.w = f.h = 1;
  f.px = &p;
  return wxs_get(f, 0, 0);
}

static int brightness(uint32_t rgb) { return (int) ((rgb >> 16 & 0xFF) + (rgb >> 8 & 0xFF) + (rgb & 0xFF)); }

// Mean brightness of the sky, above the hills.
static double sky_mean(const F1Frame &f) {
  const int floor = f.h - wx_sky_ground_rows(f) - 8;
  double sum = 0;
  for (int y = 0; y < floor; y++)
    for (int x = 0; x < f.w; x++)
      sum += brightness(at(f, x, y));
  return sum / (floor * f.w);
}

static bool same(const F1Frame &a, const uint16_t *b) {
  for (int y = 0; y < a.h; y++)
    for (int x = 0; x < a.w; x++)
      if (a.px[y * (a.stride ? a.stride : a.w) + x] != b[y * (a.stride ? a.stride : a.w) + x])
        return false;
  return true;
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

// ---- The outlines ----------------------------------------------------------

// The mockup's outline for each sky (some clouds is the clear
// sky's), and the night skies' own.
static void test_outlines() {
  CHECK(wx_sky_outline(WxIcon::SUN, false) == 0x041642);   // (4, 22, 66)
  CHECK(wx_sky_outline(WxIcon::PART, false) == 0x041642);
  CHECK(wx_sky_outline(WxIcon::MOON, false) == 0x000008);  // (0, 0, 8)
  CHECK(wx_sky_outline(WxIcon::SUN, true) == 0x000008);
  CHECK(wx_sky_outline(WxIcon::CLOUD, false) == 0x0A0E18);  // (10, 14, 24)
  CHECK(wx_sky_outline(WxIcon::FOG, false) == 0x0C0E12);    // (12, 14, 18)
  CHECK(wx_sky_outline(WxIcon::RAIN, false) == 0x040710);   // (4, 7, 16)
  CHECK(wx_sky_outline(WxIcon::STORM, false) == 0x04020C);  // (4, 2, 12)
  CHECK(wx_sky_outline(WxIcon::SNOW, false) == 0x060A18);   // (6, 10, 24)

  // Every sky, day and night, as drawn and as the panel shows it: 10 to 1 or
  // better against the feels like amber, and against white.
  for (WxIcon icon : kIcons)
    for (int night = 0; night < 2; night++) {
      const uint32_t o = wx_sky_outline(icon, night);
      CHECK(contrast(o, kWxsFeel) >= 10.0);
      CHECK(contrast(on_panel(o), on_panel(kWxsFeel)) >= 10.0);
      CHECK(contrast(o, kWxsWhite) >= 10.0);
      CHECK(contrast(on_panel(o), on_panel(kWxsWhite)) >= 10.0);
    }
  // The worst of them is the clear sky's, which the mockup put at about 10.5.
  const double clear = contrast(0x041642, kWxsFeel);
  CHECK(clear > 10.3 && clear < 10.7);
}

// ---- Every sky at every size -----------------------------------------------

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
          wx_sky(f, kIcons[i], night, ms);
          CHECK_AT(f.nt == 0, what);
          memcpy(first, g_px, sizeof(g_px));
          f = frame(s, 0xFFFF);
          wx_sky(f, kIcons[i], night, ms);
          CHECK_AT(same(f, first), what);

          // Drawn the left half of a canvas twice as wide, as a single panel
          // draws the left of a two-panel canvas: nothing past its edge.
          f = frame(s, 0x1234, s.w * 2);
          wx_sky(f, kIcons[i], night, ms);
          bool inside = true;
          for (int y = 0; y < s.h; y++)
            for (int x = s.w; x < s.w * 2; x++)
              inside = inside && g_px[y * s.w * 2 + x] == 0x1234;
          for (int y = s.h; y < 128; y++)
            for (int x = 0; x < s.w * 2; x++)
              inside = inside && g_px[y * s.w * 2 + x] == 0x1234;
          CHECK_AT(inside, what);

          // The line of facts on the ground reads: light grey 4.5 to 1 or
          // better on every pixel from the ground's top row down, all the way
          // across (WCAG's level for small text).
          f = frame(s, 0x0000);
          wx_sky(f, kIcons[i], night, ms);
          double worst = 99;
          for (int y = wx_sky_ground_top(f); y < s.h; y++)
            for (int x = 0; x < s.w; x++) {
              const double c = contrast(on_panel(kWxsLight), at(f, x, y));
              worst = c < worst ? c : worst;
            }
          CHECK_AT(worst >= 4.5, what);
        }
}

// The ground is 11 rows at 64 tall and 38 on the square, as the page's
// layouts have it; the hills never reach more than 7 rows above it.
static void test_ground() {
  for (const Size &s : kSizes) {
    F1Frame f = frame(s, 0);
    const int rows = s.h == 128 ? 38 : 11;
    CHECK(wx_sky_ground_rows(f) == rows);
    CHECK(wx_sky_ground_top(f) == s.h - rows + 3);
    // A clear day: the sky's own blue 8 rows above the ground everywhere
    // away from the sun, the dark green ground on the bottom row.
    wx_sky(f, WxIcon::SUN, false, 0);
    const WxsLight l = wxs_light(f);
    for (int x = 0; x < s.w; x++) {
      const uint32_t sky = at(f, x, s.h - rows - 8), low = at(f, x, s.h - 1);
      if (x < l.x - 3 * l.r || x > l.x + 3 * l.r)
        CHECK((sky & 0xFF) > (sky >> 16 & 0xFF) + 40);  // blue
      CHECK((low >> 8 & 0xFF) > (low >> 16 & 0xFF) && (low >> 8 & 0xFF) > (low & 0xFF));  // green
      CHECK(brightness(low) < 3 * 40);
    }
    // The top left corner is the top of the mockup's clear sky, (8, 48, 150).
    CHECK(f.px[0] == f1_565(0x083096));
    // In the snow the ground is snow: blue-grey on top, never green.
    wx_sky(f, WxIcon::SNOW, false, 0);
    for (int x = 0; x < s.w; x++) {
      const uint32_t top = at(f, x, s.h - rows + 2);
      CHECK((top & 0xFF) >= (top >> 8 & 0xFF));
    }
  }
}

// The sun on a clear day and with some clouds, where the mockup has it; the
// moon after dark; neither behind a deck of cloud.
static void test_sun_and_moon() {
  const int kAt[4][3] = {{50, 12, 8}, {107, 15, 10}, {104, 15, 10}, {100, 18, 14}};
  for (int k = 0; k < 4; k++) {
    const Size &s = kSizes[k];
    const int cx = kAt[k][0], cy = kAt[k][1], r = kAt[k][2];
    F1Frame f = frame(s, 0);
    wx_sky(f, WxIcon::SUN, false, 0);
    CHECK(at(f, cx, cy) == on_panel(0xFFFABE));      // the sun's pale core
    CHECK((at(f, cx + r, cy) >> 16 & 0xFF) >= 0xF8);  // its rim, orange
    CHECK((at(f, cx + r, cy) & 0xFF) < 0x40);

    // The moon: a crescent, lit on its left, dark where the bite is.
    f = frame(s, 0);
    wx_sky(f, WxIcon::MOON, false, 0);
    const uint32_t lit = at(f, cx - r / 2, cy), bite = at(f, cx + r / 2, cy - r / 4);
    CHECK((lit >> 16 & 0xFF) > 200 && (lit >> 8 & 0xFF) > 200);
    CHECK(brightness(bite) < 3 * 80);
    // A clear sky passed as day with `night` set is the same clear night.
    static uint16_t moon[512 * 128];
    memcpy(moon, g_px, sizeof(g_px));
    f = frame(s, 0);
    wx_sky(f, WxIcon::SUN, true, 0);
    CHECK(same(f, moon));

    // No sun gold anywhere under a deck of cloud, fog, rain or snow, by day
    // or night, or in a storm between flashes.
    for (WxIcon icon : {WxIcon::CLOUD, WxIcon::FOG, WxIcon::RAIN, WxIcon::SNOW, WxIcon::STORM})
      for (int night = 0; night < 2; night++) {
        f = frame(s, 0);
        wx_sky(f, icon, night, 0);
        int gold = 0;
        for (int y = 0; y < s.h; y++)
          for (int x = 0; x < s.w; x++) {
            const uint32_t c = at(f, x, y);
            gold += (c >> 16 & 0xFF) >= 0xF0 && (c >> 8 & 0xFF) >= 0xA0 && (c & 0xFF) < 0x80;
          }
        CHECK(gold == 0);
      }
  }
}

static int count(const F1Frame &f, bool (*is)(uint32_t)) {
  int n = 0;
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++)
      n += is(at(f, x, y));
  return n;
}
static bool is_drop(uint32_t c) { return (c & 0xFF) > (c >> 16 & 0xFF) + 90; }
static bool is_flake(uint32_t c) { return (c >> 16 & 0xFF) >= 0xC0 && (c >> 8 & 0xFF) >= 0xC8 && (c & 0xFF) >= 0xE0; }
static bool is_bolt(uint32_t c) { return (c >> 16 & 0xFF) >= 0xF8 && (c >> 8 & 0xFF) >= 0xD8 && (c & 0xFF) < 0x50; }
static bool is_star(uint32_t c) { return brightness(c) > 3 * 150; }

// What falls and flashes: rain in the rain and the storm, flakes in the snow,
// the bolt only in a flash, stars only on a clear or partly cloudy night.
static void test_weather_in_the_sky() {
  for (const Size &s : kSizes) {
    const int area = s.w * s.h;
    F1Frame f = frame(s, 0);
    for (int night = 0; night < 2; night++) {
      wx_sky(f, WxIcon::RAIN, night, 500);
      // At least half a pixel a drop: the faint tail of each, and those under
      // the deck or past the ground, don't count.
      CHECK(count(f, is_drop) > area / 85 / 2);
      wx_sky(f, WxIcon::CLOUD, night, 500);
      CHECK(count(f, is_drop) == 0);
      wx_sky(f, WxIcon::SNOW, night, 500);
      CHECK(count(f, is_drop) == 0);
    }
    wx_sky(f, WxIcon::SNOW, false, 500);
    CHECK(count(f, is_flake) > area / 95 / 3);
    // After dark the near flakes are a dimmer white, still the brightest
    // thing in the sky.
    wx_sky(f, WxIcon::SNOW, true, 500);
    CHECK(count(f, [](uint32_t c) { return brightness(c) > 3 * 190; }) > area / 95 / 3);

    // The storm flashes twice every 8 seconds: 3.0 to 3.4 s and 3.72 to 4.12 s.
    for (uint32_t ms : {3000u, 3399u, 3720u, 4119u, 11000u})
      for (int night = 0; night < 2; night++) {
        wx_sky(f, WxIcon::STORM, night, ms);
        CHECK(count(f, is_bolt) > 10);
      }
    for (uint32_t ms : {0u, 2999u, 3400u, 3719u, 4120u, 7999u}) {
      wx_sky(f, WxIcon::STORM, false, ms);
      CHECK(count(f, is_bolt) == 0);
    }
    // The bolt is clear of the text where the design mockup puts it
    // (feels like, 6x12): at x 2 row 25 on a 64x64 panel ("Feels 74°",
    // 9 letters), x 3 row 28 on 64 tall ("Feels like 74°", 14), x 4 row 54 on
    // the square.
    {
      const int tx = s.h == 128 ? 4 : s.w == 64 ? 2 : 3, ty = s.h == 128 ? 54 : s.w == 64 ? 25 : 28;
      const int tw = (s.w == 64 ? 9 : 14) * 6;
      wx_sky(f, WxIcon::STORM, false, 3100);
      int over = 0;
      for (int y = ty - 1; y <= ty + 12; y++)
        for (int x = tx - 1; x <= tx + tw; x++)
          over += is_bolt(at(f, x, y));
      CHECK(over == 0);
    }
    // In a flash the sky lights up.
    wx_sky(f, WxIcon::STORM, false, 2900);
    const double dark = sky_mean(f);
    wx_sky(f, WxIcon::STORM, false, 3100);
    CHECK(sky_mean(f) > dark + 60);
    // The bolt is only the storm's.
    wx_sky(f, WxIcon::RAIN, false, 3100);
    CHECK(count(f, is_bolt) == 0);

    // Stars: a clear night has one for every 170 pixels, about a third of
    // them bright at any moment; a cloudy night has none. Away from the moon.
    const WxsLight l = wxs_light(f);
    auto stars = [&](const F1Frame &f) {
      int n = 0;
      for (int y = 0; y < f.h; y++)
        for (int x = 0; x < f.w; x++)
          n += (abs(x - l.x) > 3 * l.r || abs(y - l.y) > 3 * l.r) && is_star(at(f, x, y));
      return n;
    };
    wx_sky(f, WxIcon::MOON, false, 0);
    CHECK(stars(f) > area / 170 / 6);
    wx_sky(f, WxIcon::CLOUD, true, 0);
    CHECK(count(f, is_star) == 0);
    wx_sky(f, WxIcon::PART, true, 0);
    CHECK(stars(f) > area / 170 / 6);
  }
}

// After dark every sky is darker than by day; clear night's sky is the
// mockup's (2, 3, 18) at the top.
static void test_night() {
  for (const Size &s : kSizes)
    for (WxIcon icon : {WxIcon::SUN, WxIcon::PART, WxIcon::CLOUD, WxIcon::FOG, WxIcon::RAIN, WxIcon::STORM,
                        WxIcon::SNOW}) {
      F1Frame f = frame(s, 0);
      wx_sky(f, icon, false, 1000);
      const double day = sky_mean(f);
      wx_sky(f, icon, true, 1000);
      CHECK(sky_mean(f) < day * 0.6);
    }
  F1Frame f = frame(kSizes[1], 0);
  wx_sky(f, WxIcon::MOON, false, 0);
  // The top row away from any star.
  int dark = 0;
  for (int x = 0; x < 64; x++)
    dark += f.px[x] == f1_565(0x020312);
  CHECK(dark > 56);
}

// Something moves within a second in every sky but a clear day's (its sun
// breathes, too slowly to see in a second). Clouds drift right.
static void test_moving() {
  static uint16_t a[512 * 128];
  for (const Size &s : kSizes)
    for (int i = 0; i < 8; i++)
      for (int night = 0; night < 2; night++) {
        if (kIcons[i] == WxIcon::SUN && !night)
          continue;
        F1Frame f = frame(s, 0);
        wx_sky(f, kIcons[i], night, 10000);
        memcpy(a, g_px, sizeof(a));
        wx_sky(f, kIcons[i], night, 11000);
        CHECK_AT(!same(f, a), kNames[i]);
      }
  // Over 2 seconds of a clear day the sun's glow changes.
  F1Frame f = frame(kSizes[1], 0);
  wx_sky(f, WxIcon::SUN, false, 0);
  memcpy(a, g_px, sizeof(a));
  wx_sky(f, WxIcon::SUN, false, 2000);
  CHECK(!same(f, a));

  // The main cloud with some clouds moves 3 pixels a second to the right:
  // its left edge on the middle row of its body, 10 seconds apart.
  auto left_edge = [](const F1Frame &f, int y) {
    for (int x = 0; x < 100; x++)
      if (brightness(at(f, x, y)) > 3 * 170)
        return x;
    return -1;
  };
  f = frame(kSizes[1], 0);
  // It starts at x 107 - 18 = 89, 37 wide, going round 128 + 37 + 10 = 175
  // pixels; at 36 s it has gone 108, so its box is at (89 + 37 + 108) % 175
  // - 37 - 2 = 20, and 10 s later at 50.
  wx_sky(f, WxIcon::PART, false, 36000);
  const int e0 = left_edge(f, 34);
  wx_sky(f, WxIcon::PART, false, 46000);
  const int e1 = left_edge(f, 34);
  CHECK(e0 >= 20 && e0 <= 24);
  CHECK(e1 - e0 >= 29 && e1 - e0 <= 31);
  // The same place after it has gone right round, 175 / 3 seconds later.
  wx_sky(f, WxIcon::PART, false, 36000 + 175000 / 3);
  CHECK(left_edge(f, 34) == e0);
}

// The glow and the cloud written the plain way, every pixel worked out on its
// own. The ones the page draws with take shortcuts (one quarter mirrored, a
// blend reused along a row) that must not move a single pixel.
static void plain_blend(F1Frame &f, int x, int y, uint32_t rgb, float k) {
  if (x < 0 || y < 0 || x >= f.w || y >= f.h)
    return;
  uint16_t &px = f.px[y * (f.stride > 0 ? f.stride : f.w) + x];
  px = f1_565(wxs_mix(wxs_888(px), rgb, k));
}
static void plain_glow(F1Frame &f, int cx, int cy, int r0, int r1, uint32_t rgb, float strength) {
  for (int y = cy - r1; y <= cy + r1; y++)
    for (int x = cx - r1; x <= cx + r1; x++) {
      const float q = sqrtf((float) ((x - cx) * (x - cx) + (y - cy) * (y - cy)));
      if (q > r1)
        continue;
      const float d = 1.0f - (q > r0 ? q - r0 : 0) / (float) (r1 - r0);
      plain_blend(f, x, y, rgb, strength * d * d);
    }
}
static void plain_cloud(F1Frame &f, int x, int y, int w, uint32_t top, uint32_t low, float opacity, int fade) {
  static const float puffs[5][3] = {
      {0.18f, 0.68f, 0.17f}, {0.38f, 0.46f, 0.24f}, {0.62f, 0.40f, 0.21f}, {0.82f, 0.66f, 0.17f}, {0.5f, 0.66f, 0.2f}};
  const int base = y + wxs_round(w * 0.62f);
  for (int i = x - 1; i <= x + w + 1; i++) {
    float edge = 1e9f;
    for (const auto &p : puffs) {
      const float q = (i - (x + p[0] * w)) / (p[2] * w);
      if (q >= -1 && q <= 1)
        edge = fminf(edge, y + p[1] * w * 0.75f - p[2] * w * sqrtf(1 - q * q));
    }
    if (edge > 1e8f)
      continue;
    const int e = wxs_round(edge), side = (i - x) < (x + w - i) ? i - x : x + w - i;
    for (int j = e; j <= base - (side < 2 ? 2 - side : 0); j++) {
      const float k = 0.55f * (j - e) / (w * 0.3f) + 0.45f * (j - y) / (float) (base - y) - 0.2f;
      const float thin = fade > 0 ? fminf(1, fmaxf(0, (fade - j) / 16.0f)) : 1;
      const int s = wxs_round(k * 6);
      if (opacity * thin > 0)
        plain_blend(f, i, j, wxs_mix(top, low, (s < 0 ? 0 : s > 6 ? 6 : s) / 6.0f), opacity * thin);
    }
  }
}

static void test_same_as_plain() {
  static uint16_t want[512 * 128];
  // A sky with something different in every pixel, or in bands as the real one.
  auto start = [](const Size &s, int bands) {
    F1Frame f = frame(s, 0, 512);
    for (int y = 0; y < s.h; y++)
      for (int x = 0; x < s.w; x++)
        f.px[y * 512 + x] = (uint16_t) wxs_hash(bands ? y / 2 : y * 512 + x);
    return f;
  };
  for (const Size &s : kSizes)
    for (int bands = 0; bands < 2; bands++) {
      // The glow: in the middle, over each edge and off the screen.
      const int at[7][2] = {{s.w / 2, s.h / 2}, {0, 5}, {s.w - 1, 12}, {s.w - 20, s.h - 1}, {3, -9}, {-12, 20}, {-200, 9}};
      for (const auto &c : at)
        for (int r : {8, 10, 14}) {
          F1Frame f = start(s, bands);
          plain_glow(f, c[0], c[1], r, r * 3, 0xFFE196, 0.8f);
          memcpy(want, g_px, sizeof(want));
          f = start(s, bands);
          wxs_glow(f, c[0], c[1], r, r * 3, 0xFFE196, 0.8f);
          CHECK(memcmp(want, g_px, sizeof(want)) == 0);
        }
      // The cloud: every width up to the widest, solid, thin and fading out.
      for (int w = 12; w <= kWxsCloudMax; w++)
        for (int k = 0; k < 9; k++) {
          const int x = k % 3 == 0 ? 6 : k % 3 == 1 ? -w / 2 : s.w - w / 2, y = k == 4 ? -7 : k;
          const float opacity = k < 3 ? 1.0f : 0.8f;
          const int fade = k < 6 ? 0 : 24;
          F1Frame f = start(s, bands);
          plain_cloud(f, x, y, w, 0xFFFFFF, 0x5C76A5, opacity, fade);
          memcpy(want, g_px, sizeof(want));
          f = start(s, bands);
          wxs_cloud(f, x, y, w, 0xFFFFFF, 0x5C76A5, opacity, fade);
          CHECK(memcmp(want, g_px, sizeof(want)) == 0);
        }
    }
}

// Something that isn't an icon (a value past the last) draws as cloudy.
static void test_unknown_icon() {
  static uint16_t cloudy[512 * 128];
  F1Frame f = frame(kSizes[1], 0);
  wx_sky(f, WxIcon::CLOUD, false, 500);
  memcpy(cloudy, g_px, sizeof(cloudy));
  wx_sky(f, (WxIcon) 200, false, 500);
  CHECK(same(f, cloudy));
  // No pixels, no screen: nothing drawn, nothing read.
  F1Frame none;
  none.px = nullptr;
  none.nt = 3;
  wx_sky(none, WxIcon::SUN, false, 0);
  CHECK(none.nt == 0);
}

static void dump(const char *dir) {
  char name[96];
  for (const Size &s : kSizes)
    for (int i = 0; i < 8; i++)
      for (int night = 0; night < 2; night++) {
        if (night && (kIcons[i] == WxIcon::SUN || kIcons[i] == WxIcon::MOON))
          continue;
        F1Frame f = frame(s, 0);
        // A storm at its first flash, everything else at the same moment.
        wx_sky(f, kIcons[i], night, kIcons[i] == WxIcon::STORM ? 3100 : 20000);
        snprintf(name, sizeof(name), "%dx%d-%s%s-%06X", s.w, s.h, kNames[i], night ? "-night" : "",
                 (unsigned) wx_sky_outline(kIcons[i], night));
        save_ppm(dir, name, f);
      }
  // The moving frames: 5 a second for 8 seconds at 128x64, as the page redraws.
  for (int i = 0; i < 8; i++)
    for (int night = 0; night < 2; night++) {
      if (night && (kIcons[i] == WxIcon::SUN || kIcons[i] == WxIcon::MOON))
        continue;
      for (int t = 0; t < 40; t++) {
        F1Frame f = frame(kSizes[1], 0);
        wx_sky(f, kIcons[i], night, 20000 + t * 200);
        snprintf(name, sizeof(name), "move-%s%s-%02d", kNames[i], night ? "-night" : "", t);
        save_ppm(dir, name, f);
      }
    }
}

int main(int argc, char **argv) {
  test_outlines();
  test_every_pixel();
  test_ground();
  test_sun_and_moon();
  test_weather_in_the_sky();
  test_night();
  test_moving();
  test_same_as_plain();
  test_unknown_icon();
  if (argc == 3 && strcmp(argv[1], "--ppm") == 0)
    dump(argv[2]);
  printf("test_weather_sky: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
