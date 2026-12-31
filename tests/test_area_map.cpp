// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The area map's reader and drawing (area_map.h), on the area around Dallas
// and Fort Worth (fixtures/area_map/, made by scripts/build_area_map.py).
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "area_map_keep.h"

using namespace espn;

static int failures = 0;
#define CHECK(c) \
  do { \
    if (!(c)) { \
      printf("FAIL line %d: %s\n", __LINE__, #c); \
      failures++; \
    } \
  } while (0)

using Bytes = std::vector<uint8_t>;

static void put32(Bytes &b, size_t at, uint32_t v) {
  for (int i = 0; i < 4; i++)
    b[at + i] = (uint8_t) (v >> (8 * i));
}
// Makes a changed file's length and checksum right again.
static void seal(Bytes &b) {
  put32(b, 20, (uint32_t) b.size());
  put32(b, 24, area_crc(b.data() + kAreaHead, b.size() - kAreaHead));
}
static bool reads(const Bytes &b) {
  // An exact copy on the heap, so the sanitizer build sees a read past the end
  std::vector<uint8_t> copy(b);
  AreaMap m;
  const bool ok = m.read(copy.data(), copy.size());
  CHECK(ok == m.ok());
  if (ok) {
    float sum = 0;
    for (int kind = 0; kind < 256; kind++)
      for (int form = 0; form < 3; form++)
        m.each((AreaKind) kind, (AreaForm) form, [&](const AreaShape &s) {
          for (int i = 0; i < s.n; i++)
            sum += s.e(i) + s.no(i);
        });
    CHECK(std::isfinite(sum));
  }
  return ok;
}

// A file of one area: a 20 km square with its middle at the center.
static Bytes square() {
  Bytes b(kAreaHead, 0);
  memcpy(b.data(), "GDAM", 4);
  b[4] = kAreaVersion;
  b[5] = 1;
  b[6] = 100;
  const uint8_t head[8] = {(uint8_t) AreaKind::WATER, (uint8_t) AreaForm::AREA, 1, 0, 20, 0, 0, 0};
  b.insert(b.end(), head, head + 8);
  const int16_t pts[8] = {-1000, -1000, 1000, -1000, 1000, 1000, -1000, 1000};
  const uint8_t shape[4] = {4, 0, 0, 0};
  b.insert(b.end(), shape, shape + 4);
  for (int16_t v : pts) {
    b.push_back((uint8_t) v);
    b.push_back((uint8_t) (v >> 8));
  }
  seal(b);
  return b;
}

static std::string name_of(float lat, float lon) {
  char n[kAreaNameMax];
  return area_name(area_of(lat, lon), n) ? n : "";
}

static void test_names() {
  CHECK(name_of(32.78f, -96.80f) == "n330w0970.gdam");
  CHECK(name_of(-33.87f, 151.21f) == "s340e1510.gdam");
  CHECK(name_of(51.75f, 0.25f) == "n520e0005.gdam");
  CHECK(name_of(-0.1f, -0.1f) == "n000e0000.gdam");
  CHECK(name_of(-17.0f, 179.9f) == "s170w1800.gdam");
  CHECK(name_of(-17.0f, -179.9f) == "s170w1800.gdam");
  CHECK(name_of(NAN, 0) == "");
  CHECK(name_of(91, 0) == "");
  CHECK(name_of(0, 181) == "");
  CHECK(!AreaId{}.ok());
}

static void test_square() {
  const Bytes b = square();
  AreaMap m;
  CHECK(m.read(b.data(), b.size()));
  // 1 km a pixel: 20 by 20 pixels in the middle, each once
  std::vector<int> hit(64 * 32, 0);
  const AreaView v{0, 0, 1, 64, 32};
  CHECK(area_fill(m, AreaKind::WATER, v, [&](int x, int y) { hit[y * 64 + x]++; }));
  int n = 0;
  for (int y = 0; y < 32; y++)
    for (int x = 0; x < 64; x++) {
      CHECK(hit[y * 64 + x] == (x >= 22 && x < 42 && y >= 6 && y < 26));
      n += hit[y * 64 + x];
    }
  CHECK(n == 400);
  // Its left edge off the picture, and the whole of it off each side
  n = 0;
  area_fill(m, AreaKind::WATER, {32, 0, 1, 64, 32}, [&](int x, int y) { n += x < 10 && y >= 6 && y < 26 ? 1 : 1000; });
  CHECK(n == 200);
  for (int side = 0; side < 4; side++) {
    n = 0;
    const float e = side == 0 ? 99 : side == 1 ? -99 : 0, north = side == 2 ? 99 : side == 3 ? -99 : 0;
    area_fill(m, AreaKind::WATER, {e, north, 1, 64, 32}, [&](int, int) { n++; });
    CHECK(n == 0);
  }
  CHECK(!area_fill(m, AreaKind::WATER, {0, 0, 1, 0, 32}, [](int, int) {}));
}

static void test_damage() {
  const Bytes good = square();
  CHECK(reads(good));
  AreaMap none;
  CHECK(!none.read(nullptr, 0) && !none.ok() && !none.id().ok());
  none.each(AreaKind::ROAD, AreaForm::LINE, [](const AreaShape &) { CHECK(false); });
  for (size_t n = 0; n < good.size(); n++)
    CHECK(!reads(Bytes(good.begin(), good.begin() + n)));
  // One wrong byte anywhere after the header fails the checksum
  for (size_t i = kAreaHead; i < good.size(); i++) {
    Bytes b = good;
    b[i] ^= 0x10;
    CHECK(!reads(b));
  }
  // The same with a checksum that fits: never past the end, whatever it says
  for (size_t i = 4; i < kAreaHead + 12; i++)
    for (int v = 0; v < 256; v += 5) {
      Bytes b = good;
      b[i] = (uint8_t) v;
      seal(b);
      reads(b);
    }
  Bytes b = good;
  b[4] = kAreaVersion + 1;
  CHECK(!reads(b));
  b = good;
  b.resize(kAreaMaxBytes + 2, 0);
  seal(b);
  CHECK(!reads(b));
}

// A later file can bring layers this reader has never heard of.
static void test_unknown_layer() {
  for (const bool known_form : {false, true}) {
    Bytes b = square();
    const Bytes water(b.begin() + kAreaHead, b.end());
    b.resize(kAreaHead);
    b[5] = 2;
    const Bytes odd = known_form ? Bytes{200, 1, 1, 0, 8, 0, 0, 0, 1, 0, 0, 0, 5, 0, 5, 0}
                                 : Bytes{1, 9, 3, 0, 6, 0, 0, 0, 255, 255, 255, 255, 255, 255};
    b.insert(b.end(), odd.begin(), odd.end());
    b.insert(b.end(), water.begin(), water.end());
    seal(b);
    CHECK(reads(b));
    AreaMap m;
    CHECK(m.read(b.data(), b.size()));
    int n = 0;
    m.each(AreaKind::WATER, AreaForm::AREA, [&](const AreaShape &) { n++; });
    m.each(AreaKind::ROAD, AreaForm::LINE, [&](const AreaShape &) { n += 100; });
    CHECK(n == 1);
  }
}

static void test_dallas(const char *picture) {
  std::ifstream f("fixtures/area_map/n330w0970.gdam", std::ios::binary);
  const Bytes b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  AreaMap m;
  CHECK(m.read(b.data(), b.size()));
  if (!m.ok())
    return;
  CHECK(m.id() == area_of(32.78f, -96.80f));
  CHECK(m.lat() == 33.0f && m.lon() == -97.0f);
  CHECK(fabsf(m.reach_e() - 60) < 0.01f && fabsf(m.reach_n() - 60) < 0.01f);
  int motorways = 0, last = 0;
  m.each(AreaKind::ROAD, AreaForm::LINE, [&](const AreaShape &s) {
    CHECK(s.n >= 2 && s.rank >= last && s.rank <= 4);
    last = s.rank;
    motorways += s.rank == 1;
    for (int i = 0; i < s.n; i++)
      CHECK(fabsf(s.e(i)) <= 60.01f && fabsf(s.no(i)) <= 60.01f);
  });
  CHECK(motorways > 10);
  // DFW's runway 17C/35C, where OurAirports has it
  float best = 99;
  const float e = m.east(-97.0262f), n = m.north(32.8983f);
  m.each(AreaKind::RUNWAY, AreaForm::LINE, [&](const AreaShape &s) {
    CHECK(s.n == 2);
    const float mid = hypotf((s.e(0) + s.e(1)) / 2 - e, (s.no(0) + s.no(1)) / 2 - n);
    best = fminf(best, mid);
  });
  CHECK(best < 0.6f);
  // Lake Lewisville is water, downtown Dallas isn't
  auto wet = [&](float lat, float lon) {
    int hits = 0;
    area_fill(m, AreaKind::WATER, {m.east(lon), m.north(lat), 0.1f, 1, 1}, [&](int, int) { hits++; });
    return hits == 1;
  };
  CHECK(wet(33.10f, -96.96f));
  CHECK(!wet(32.78f, -96.80f));

  // The whole of it at 128x64, 0.4 km a pixel, around Dallas
  std::vector<uint8_t> px(128 * 64 * 3, 0);
  auto put = [&](int x, int y, uint32_t c) {
    CHECK(x >= 0 && y >= 0 && x < 128 && y < 64);
    for (int k = 0; k < 3; k++)
      px[(y * 128 + x) * 3 + k] = (uint8_t) (c >> (16 - 8 * k));
  };
  const AreaView v{m.east(-97.0f), m.north(32.9f), 0.4f, 128, 64};
  int water = 0, road = 0, light = 0;
  CHECK(area_fill(m, AreaKind::WATER, v, [&](int x, int y) { put(x, y, 0x082A60); water++; }));
  area_lines(m, AreaKind::RIVER, v, [&](int x, int y, uint8_t) { put(x, y, 0x061C40); });
  for (int rank = 4; rank > 0; rank--)
    area_lines(m, AreaKind::ROAD, v, [&](int x, int y, uint8_t r) {
      if (r == rank) {
        put(x, y, rank == 1 ? 0x96581C : 0x4A2C0E);
        road++;
      }
    });
  area_points(m, AreaKind::LIGHT, v, [&](int x, int y, uint8_t r) { put(x, y, r == 3 ? 0xFFD890 : 0x806840); light++; });
  area_lines(m, AreaKind::RUNWAY, v, [&](int x, int y, uint8_t) { put(x, y, 0xD7E1F0); });
  CHECK(water > 150 && water < 1500);
  CHECK(road > 500);
  CHECK(light > 50);
  if (picture != nullptr) {
    std::ofstream o(picture, std::ios::binary);
    o << "P6\n128 64\n255\n";
    o.write((const char *) px.data(), (std::streamsize) px.size());
  }
}

static std::vector<uint8_t> load(const std::string &p) {
  std::ifstream i(p, std::ios::binary);
  CHECK(i.good());
  return {std::istreambuf_iterator<char>(i), {}};
}

static bool file_there(const std::string &p) { return access(p.c_str(), F_OK) == 0; }

static void put_file(const std::string &p, const std::vector<uint8_t> &b) {
  std::ofstream o(p, std::ios::binary);
  o.write((const char *) b.data(), (std::streamsize) b.size());
}

static void fill(PsBytes &p, const std::vector<uint8_t> &b) {
  CHECK(p.alloc(b.size()));
  memcpy(p.data(), b.data(), b.size());
}

static int save_all(AreaKeep &k) {
  for (int i = 0; i < 40; i++)
    if (int r = k.save_piece())
      return r;
  return 0;
}

// When the panel reads its map, and the copy it keeps.
static void test_keep() {
  const std::vector<uint8_t> dallas = load("fixtures/area_map/n330w0970.gdam");
  const std::vector<uint8_t> bay = load("fixtures/area_map/n380w1225.gdam");
  const AreaId d = area_of(32.78f, -96.80f), b = area_of(37.77f, -122.42f);
  char tmp[] = "/tmp/area_map_XXXXXX";
  CHECK(mkdtemp(tmp) != nullptr);
  const std::string copy = std::string(tmp) + "/area.gdam";
  PsBytes in;
  {
    AreaKeep k;
    k.setup(tmp);
    CHECK(!k.due(1000));  // no town yet
    CHECK(!k.want(AreaId{}));
    CHECK(!k.want(d));
    CHECK(k.map() == nullptr && k.due(1000));
    fill(in, bay);
    CHECK(!k.take(d, in, 1000));  // another area's map
    CHECK(k.map() == nullptr);
    CHECK(k.failed(d, 0, false, 0, 1000, 7) > 0);
    CHECK(!k.due(1001));
    CHECK(k.due(1000 + kAreaNoneMs));
    CHECK(k.failed(d, 404, false, 0, 1000, 7) >= kAreaNoneMs);  // no map for the area
    CHECK(!k.due(1000 + kAreaNoneMs - 1));
    fill(in, dallas);
    CHECK(k.take(d, in, 2000));
    CHECK(k.map() != nullptr && k.map()->id() == d);
    CHECK(!k.due(2000) && !k.due(2000 + kAreaAgainMs - 1) && k.due(2000 + kAreaAgainMs));
    CHECK(save_all(k) == 1);
    CHECK(load(copy) == dallas);
    // The same file again is not written again.
    ::unlink(copy.c_str());
    fill(in, dallas);
    CHECK(k.take(d, in, 3000));
    CHECK(save_all(k) == 0 && !file_there(copy));
    // A failed read keeps the map that is up.
    CHECK(k.failed(d, 503, false, 0, 4000, 7) > 0);
    CHECK(k.map() != nullptr);
    put_file(copy, dallas);
  }
  {
    // The next start: the copy is up at once, and the server is asked once.
    AreaKeep k;
    k.setup(tmp);
    CHECK(k.want(d));
    CHECK(k.map() != nullptr && k.map()->id() == d && k.due(10));
    CHECK(!k.want(d));  // no change
    // The town moves: its map and copy go, and a read for the old town is
    // dropped without counting as a failure.
    CHECK(!k.want(b));
    CHECK(k.map() == nullptr && !file_there(copy));
    fill(in, dallas);
    CHECK(k.take(d, in, 20) && k.map() == nullptr);
    CHECK(k.failed(d, 0, false, 0, 20, 7) == 0 && k.due(20));
    fill(in, bay);
    CHECK(k.take(b, in, 30) && k.map() != nullptr);
    // Moved again with the copy half written.
    for (int i = 0; i < 3; i++)
      CHECK(k.save_piece() == 0);
    CHECK(file_there(copy));
    CHECK(!k.want(d));
    CHECK(!file_there(copy) && k.save_piece() == 0);
    CHECK(!k.want(AreaId{}) && !k.due(40));  // the town was cleared
  }
  // A copy cut short, one with a bad byte, and one of another area are
  // dropped, and the map is read again.
  std::vector<uint8_t> cut(dallas.begin(), dallas.begin() + 8192), bad = dallas;
  bad[5000] ^= 1;
  for (const std::vector<uint8_t> &x : {cut, bad, bay, std::vector<uint8_t>{}, std::vector<uint8_t>(60000, 0)}) {
    put_file(copy, x);
    AreaKeep k;
    k.setup(tmp);
    CHECK(!k.want(d));
    CHECK(k.map() == nullptr && k.due(10) && !file_there(copy));
  }
  {
    // No storage area, and a folder that can't be written.
    AreaKeep k, w;
    k.setup("");
    w.setup("/nowhere/maps");
    for (AreaKeep *p : {&k, &w}) {
      CHECK(!p->want(d));
      fill(in, dallas);
      CHECK(p->take(d, in, 10) && p->map() != nullptr);
    }
    CHECK(save_all(k) == 0 && save_all(w) == -1);
    CHECK(w.map() != nullptr && w.save_piece() == 0);
  }
  CHECK(rmdir(tmp) == 0);
}

int main(int argc, char **argv) {
  test_names();
  test_square();
  test_damage();
  test_unknown_layer();
  test_keep();
  test_dallas(argc > 1 ? argv[1] : nullptr);
  if (failures == 0)
    printf("area map: all passed\n");
  return failures != 0;
}
