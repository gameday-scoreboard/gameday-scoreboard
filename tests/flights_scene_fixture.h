// A scene for the tests of the Flights page's looks: four planes around a
// home at 32.78 N, 96.80 W (downtown Dallas), worked out by hand, and a
// frame of any of the four screen sizes over one pixel buffer.
#pragma once

#include <cstdio>
#include <cstring>

#include "flights_scene.h"

namespace fltest {

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    fltest::checks++;                                                          \
    if (!(cond)) {                                                             \
      fltest::failures++;                                                      \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

static uint16_t g_px[256 * 128];

// A cleared frame w by h over g_px.
inline F1Frame frame(int w, int h) {
  F1Frame f;
  f.w = w;
  f.h = h;
  f.px = g_px;
  f.stride = w;
  memset(g_px, 0, sizeof(g_px));
  return f;
}

inline uint16_t px(const F1Frame &f, int x, int y) { return g_px[y * f.w + x]; }

// The text a frame holds that starts with `s`, or nullptr.
inline const F1Text *text(const F1Frame &f, const char *s) {
  for (uint8_t i = 0; i < f.nt; i++)
    if (strncmp(f.t[i].s, s, strlen(s)) == 0)
      return &f.t[i];
  return nullptr;
}

inline Plane plane(const char *call, const char *type, float dist_km, float brg_deg, float track, int32_t alt_ft,
                   float gs_kt, int16_t vrate) {
  Plane p;
  snprintf(p.call, sizeof(p.call), "%s", call);
  snprintf(p.hex, sizeof(p.hex), "a%05x", (unsigned) (dist_km * 100));
  snprintf(p.type, sizeof(p.type), "%s", type);
  p.dist_km = dist_km;
  p.brg_deg = brg_deg;
  p.track = track;
  p.alt_ft = alt_ft;
  p.gs_kt = gs_kt;
  p.vrate_fpm = vrate;
  return p;
}

struct Scene {
  Sky sky;
  Route route;
  FlScene s;
};

// SWA1555 2 km north of home flying south at 161 kt (185 mph), 1,875 ft,
// climbing: over home in about 24 s. Then JTL939 4.2 km west-southwest,
// N5NR 9.7 km southeast, EJA926 11.4 km northeast. The outer ring is 10 mi.
inline void scene(Scene &sc, int planes = 4) {
  sc = Scene{};
  const Plane all[4] = {plane("SWA1555", "B737", 2.0f, 0.0f, 180.0f, 1875, 161.0f, 900),
                        plane("JTL939", "C56X", 4.2f, 250.0f, 60.0f, 400, 120.0f, 0),
                        plane("N5NR", "C172", 9.7f, 130.0f, 310.0f, 2150, 95.0f, 0),
                        plane("EJA926", "E55P", 11.4f, 45.0f, 250.0f, 2025, 210.0f, -700)};
  for (int i = 0; i < planes && i < 4; i++)
    sc.sky.p[sc.sky.n++] = all[i];
  sc.route.found = true;
  snprintf(sc.route.call, sizeof(sc.route.call), "SWA1555");
  snprintf(sc.route.from, sizeof(sc.route.from), "DAL");
  snprintf(sc.route.to, sizeof(sc.route.to), "HOU");
  sc.s.sky = &sc.sky;
  sc.s.card = 0;
  sc.s.route = &sc.route;
  sc.s.cpa.secs = 24.0f;
  sc.s.cpa.km = 0.0f;
  sc.s.radius_km = 16.09f;
  sc.s.radius = "10 mi";
}

inline int done(const char *name) {
  printf("%s: %d checks, %d failures\n", name, checks, failures);
  return failures ? 1 : 0;
}

}  // namespace fltest
