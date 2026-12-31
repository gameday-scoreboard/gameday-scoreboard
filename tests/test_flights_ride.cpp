// Ride along (flights_ride.h): the camera and the light worked out by hand,
// then every screen size over the Dallas map (fixtures/area_map/) by day, at
// sunset and at night, with and without a map.
#include <fstream>
#include <iterator>
#include <string>

#include "flights_scene_fixture.h"
#include "flights_looks.h"

using namespace fltest;

static const int kSizes[5][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
// December 30, 2026 in Dallas: 12:30 PM, 5:25 PM, 9:30 PM
constexpr int64_t kNoon = 1798655400, kDusk = 1798673100, kNight = 1798687800;

static int light(uint16_t v) { return (v >> 11) * 2 + (v >> 5 & 63) + (v & 31) * 2; }
// Mean light over the scene's rows from y0 to y1
static float mean(const F1Frame &f, int y0, int y1) {
  const int w = flt::ride_lay(f.w, f.h).w;
  long sum = 0;
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < w; x++) sum += light(px(f, x, y));
  return (float) sum / (float) (w * (y1 - y0));
}
static uint32_t print(const F1Frame &f) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < f.w * f.h; i++) h = (h ^ g_px[i]) * 16777619u;
  return h;
}
// How many of the ground's pixels are more blue than green
static int blue(const F1Frame &f) {
  int n = 0;
  for (int y = 24; y < 55; y++)
    for (int x = 0; x < f.w; x++) n += (px(f, x, y) & 31) * 2 > (px(f, x, y) >> 5 & 63);
  return n;
}

int main() {
  std::ifstream in("fixtures/area_map/n330w0970.gdam", std::ios::binary);
  const std::string file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  AreaMap map;
  CHECK(map.read((const uint8_t *) file.data(), file.size()));

  // The camera, 1 km up facing north on the 128x64: a place 10 km ahead is
  // 165 / 10 rows under the horizon's 15, and 2 km to its right 33 columns over
  flt::RideEye v;
  v.e = 3, v.n = 4, v.alt = 1, v.fe = 0, v.fn = 1, v.at = flt::ride_lay(128, 64), v.cx = 64;
  float x = 0, y = 0, d = 0;
  CHECK(v.see(5, 14, x, y, d));
  CHECK(fabsf(x - 97) < 0.01f && fabsf(y - 31.5f) < 0.01f && fabsf(d - 10) < 0.01f);
  CHECK(!v.see(3, 3, x, y, d));  // behind
  v.fe = 1, v.fn = 0;            // facing east, north is on the left
  CHECK(v.see(13, 6, x, y, d) && fabsf(x - 31) < 0.01f);

  Scene sc;
  scene(sc);
  Plane &p = sc.sky.p[0];
  p.lat = 32.90f, p.lon = -97.04f, p.alt_ft = 3000;
  // The light: day at noon, night at night, warm at dusk with the sun off the
  // right wing of a plane flying south
  flt::RideLight t = flt::ride_light(p, 180, kNoon, -1);
  CHECK(t.day == 1 && t.warm == 0);
  t = flt::ride_light(p, 180, kNight, -1);
  CHECK(t.day == 0 && t.warm == 0);
  t = flt::ride_light(p, 180, kDusk, -1);
  CHECK(t.day > 0 && t.day < 1 && t.warm > 0.8f && fabsf(t.side - 62) < 3);
  // With no time the hour stands in, and with neither it is night
  CHECK(flt::ride_light(p, 180, 0, 13).day == 1);
  CHECK(flt::ride_light(p, 180, 0, 23).day == 0);
  CHECK(flt::ride_light(p, 180, 0, -1).day == 0);

  // Which picture
  const struct { const char *type; int kind; } kKind[] = {
      {"B738", 0}, {"A321", 0}, {"E75L", 0}, {"B77W", 0}, {"C17", 0},  {"CRJ9", 1}, {"E145", 1}, {"GLF5", 1}, {"C56X", 1}, {"B712", 1},
      {"DH8D", 2}, {"AT76", 2}, {"BE20", 2}, {"C130", 2}, {"C172", 3}, {"SR22", 3}, {"BE36", 3}, {"EC35", 4}, {"R44", 4}};
  for (auto &k : kKind) {
    Plane q = p;
    snprintf(q.type, sizeof(q.type), "%s", k.type);
    if (flt::ride_kind(q) != k.kind) printf("%s is %d\n", k.type, flt::ride_kind(q));
    CHECK(flt::ride_kind(q) == k.kind);
  }
  CHECK(flt::ride_tail(p) == 0x2C48C8);  // SWA1555
  Plane own = p;
  snprintf(own.call, sizeof(own.call), "N5NR");
  CHECK(flt::ride_tail(own) == kFlGold);

  for (auto &size : kSizes) {
    F1Frame f = frame(size[0], size[1]);
    const flt::RideLay a = flt::ride_lay(f.w, f.h);
    float bright[3];
    int i = 0;
    sc.s.map = &map;
    for (int64_t utc : {kNoon, kDusk, kNight}) {
      sc.s.utc = utc;
      fl_draw_look(FlLook::RIDE, f, sc.s);
      bright[i++] = mean(f, 0, a.h);
      CHECK(text(f, "SWA1555") != nullptr);
    }
    CHECK(bright[0] > bright[1] && bright[1] > bright[2]);
    // The map shows: the same moment without it is another picture
    for (int64_t utc : {kNoon, kNight}) {
      sc.s.utc = utc;
      sc.s.map = &map;
      fl_draw_look(FlLook::RIDE, f, sc.s);
      const uint32_t with = print(f);
      sc.s.map = nullptr;
      fl_draw_look(FlLook::RIDE, f, sc.s);
      CHECK(print(f) != with);
    }
    // Every height, way and picture draws, the ground and an unknown height too
    sc.s.map = &map;
    for (int32_t ft : {(int32_t) kAltUnknown, (int32_t) -200, (int32_t) 0, (int32_t) 900, (int32_t) 17000, (int32_t) 45000})
      for (float trk : {0.0f, 77.0f, 245.0f, 359.9f, NAN})
        for (const char *type : {"B738", "CRJ9", "DH8D", "C172", "EC35"}) {
          Scene all = sc;
          all.s.sky = &all.sky, all.s.route = &all.route;
          Plane &q = all.sky.p[0];
          q.alt_ft = ft, q.track = trk, q.ground = ft == 0;
          snprintf(q.type, sizeof(q.type), "%s", type);
          all.s.ms = (uint32_t) (trk > 0 ? trk * 900 : 0);
          all.s.utc = kDusk;
          fl_draw_look(FlLook::RIDE, f, all.s);
          CHECK(mean(f, 0, a.h) > 3);
        }
    // Nothing of the scene beside it: only the words, their arrow and the line
    if (a.w < f.w)
      for (float trk = 0; trk < 360; trk += 20) {
        Scene night = sc;
        night.s.sky = &night.sky, night.s.route = &night.route;
        night.sky.p[0].track = trk;
        night.s.utc = kNight;
        fl_draw_look(FlLook::RIDE, f, night.s);
        int stray = 0;
        for (int y = 0; y < f.h; y++)
          for (int x = a.w + 3; x < f.w; x++) {
            bool word = y >= 43 && y < 53 && x < a.w + 16;  // the arrow
            for (int i = 0; i < f.nt; i++)
              word = word || (y >= f.t[i].y - 1 && y < f.t[i].y + 17);
            stray += !word && g_px[y * f.w + x] != 0;
          }
        for (int y = 0; y < f.h; y++)
          stray += g_px[y * f.w + a.w] != 0;
        CHECK(stray == 0);
      }
    // About to pass overhead: every word ends on the screen, the longest countdown too
    for (int secs : {7, 45, 120, 179}) {
      Scene over = sc;
      over.s.sky = &over.sky, over.s.route = &over.route;
      over.s.cpa.km = 0.1f, over.s.cpa.secs = (float) secs;
      fl_draw_look(FlLook::RIDE, f, over.s);
      int off = 0;
      for (int k = 0; k < f.nt; k++) {
        const int left = f.t[k].x, w = f1_text_w(f.t[k].s, f.t[k].font);
        if (left >= 0 && left + w <= f.w) continue;
        off++;
        printf("%dx%d, %d s: \"%s\" runs from %d to %d\n", f.w, f.h, secs, f.t[k].s, left, left + w);
      }
      CHECK(off == 0);
    }
    // A quiet sky says so
    CHECK(text(f, "Quiet sky") == nullptr);
    sc.s.quiet = true;
    fl_draw_look(FlLook::RIDE, f, sc.s);
    CHECK(text(f, "Quiet sky") != nullptr);
    sc.s.quiet = false;
  }

  // Water: low over a lake (Lewisville, north of Dallas) the ground is blue,
  // and without the map it isn't
  p.lat = 33.07f, p.lon = -96.98f, p.alt_ft = 2500, p.track = 0;
  sc.s.utc = kNoon, sc.s.map = &map;
  F1Frame f = frame(128, 64);
  fl_draw_look(FlLook::RIDE, f, sc.s);
  const int wet = blue(f);
  sc.s.map = nullptr;
  fl_draw_look(FlLook::RIDE, f, sc.s);
  if (wet <= 300 || blue(f) >= wet / 2) printf("lake: %d blue, %d without the map\n", wet, blue(f));
  CHECK(wet > 300 && blue(f) < wet / 2);
  return done("flights_ride");
}
