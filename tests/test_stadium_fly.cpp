// Host tests for the stadium flyover's file and drawing
// (components/gameday/stadium_fly.h). Build with `make` in tests/.
//
// The files are made here, byte by byte from the layout written at the top of
// stadium_fly.h, with pictures stored uncompressed inside zlib's wrapper, so
// nothing the reader works out is used to make what it reads.
#include <cstdio>
#include <vector>

#include "stadium_fly.h"

using namespace espn;

static int failures = 0;
#define CHECK(cond)                                          \
  do {                                                       \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

using Bytes = std::vector<uint8_t>;

static void put16(Bytes &b, int v) {
  b.push_back((uint8_t) v);
  b.push_back((uint8_t) (v >> 8));
}
static void put32(Bytes &b, uint32_t v) {
  for (int i = 0; i < 4; i++)
    b.push_back((uint8_t) (v >> (8 * i)));
}
static void set32(Bytes &b, size_t at, uint32_t v) {
  for (int i = 0; i < 4; i++)
    b[at + i] = (uint8_t) (v >> (8 * i));
}

// CRC-32 as zlib and PNG define it, from its table form.
static uint32_t crc32_table(const uint8_t *p, size_t n) {
  static uint32_t t[256];
  if (t[1] == 0)
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++)
        c = c & 1 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
  uint32_t c = 0xFFFFFFFF;
  for (size_t i = 0; i < n; i++)
    c = t[(c ^ p[i]) & 255] ^ (c >> 8);
  return ~c;
}
// The checksum over a changed file, so a test reaches the check after it.
static void seal(Bytes &b) { set32(b, b.size() - 4, crc32_table(b.data(), b.size() - 4)); }

// zlib's wrapper around one stored block.
static Bytes stored(const Bytes &raw) {
  Bytes z{0x78, 0x01, 0x01};
  put16(z, (int) raw.size());
  put16(z, (int) ~raw.size());
  z.insert(z.end(), raw.begin(), raw.end());
  uint32_t a = 1, b = 0;
  for (uint8_t v : raw) {
    a = (a + v) % 65521;
    b = (b + a) % 65521;
  }
  const uint32_t adler = b << 16 | a;
  for (int i = 3; i >= 0; i--)
    z.push_back((uint8_t) (adler >> (8 * i)));
  return z;
}

constexpr int kRoad = 1;   // the one color a car may show on
constexpr int kN = kFlyW * kFlyH;

// Color i is (i, 2i, 160): never a road's color. Color 1 is.
static void color_of(int i, uint8_t *rgb) {
  rgb[0] = (uint8_t) i, rgb[1] = (uint8_t) (2 * i), rgb[2] = 160;
  if (i == kRoad)
    rgb[0] = 200, rgb[1] = 150, rgb[2] = 40;
}
static uint16_t plain(int i) {
  uint8_t c[3];
  color_of(i, c);
  return (uint16_t) (c[0] >> 3 << 11 | c[1] >> 2 << 5 | c[2] >> 3);
}

// Picture k: color 10 + k on the left half and 20 + k on the right, with a
// road across rows 24 to 30. The last one has two lit boxes on rows 40 to 44:
// level 15 at x 10 to 19 and level 5 at x 30 to 39.
static Bytes picture(int k, bool lit) {
  Bytes p(kN * 2, 0);
  for (int y = 0; y < kFlyH; y++)
    for (int x = 0; x < kFlyW; x++) {
      p[y * kFlyW + x] = (uint8_t) (y >= 24 && y <= 30 ? kRoad : (x < 64 ? 10 : 20) + k);
      if (lit && y >= 40 && y <= 44)
        p[kN + y * kFlyW + x] = x >= 10 && x <= 19 ? 15 : x >= 30 && x <= 39 ? 5 : 0;
    }
  return p;
}

struct Cam {
  int x, y, z;  // hundredths
};
// The camera comes in from the south, looking at the middle of the road.
static const std::vector<Cam> kCams = {{0, -10000, 6000}, {0, -8000, 5000}, {0, -6000, 4000}};

static Bytes make(const std::vector<Cam> &cams, const std::vector<Bytes> &pics,
                  const std::vector<std::vector<int>> &roads = {{-5000, 0, 5000, 0}}) {
  Bytes b{'G', 'D', 'F', '2'};
  put16(b, kFlyW);
  put16(b, kFlyH);
  put16(b, (int) cams.size());
  put16(b, (int) roads.size());
  for (int i = 0; i < 3; i++)
    put16(b, 0);  // looks at 0, 0, 0
  for (int i = 0; i < kFlyColors; i++) {
    uint8_t c[3];
    color_of(i, c);
    b.insert(b.end(), c, c + 3);
  }
  for (const auto &r : roads)
    b.push_back((uint8_t) (r.size() / 2));
  while (b.size() % 4)
    b.push_back(0);
  for (const auto &r : roads)
    for (int v : r)
      put16(b, v);
  std::vector<Bytes> z;
  for (const Bytes &p : pics)
    z.push_back(stored(p));
  uint32_t off = (uint32_t) (b.size() + cams.size() * 16);
  for (size_t i = 0; i < cams.size(); i++) {
    const Bytes &zi = z[i % z.size()];
    put16(b, cams[i].x);
    put16(b, cams[i].y);
    put16(b, cams[i].z);
    put16(b, 0);
    put32(b, off);  // one picture for every camera: the same bytes each time
    put32(b, (uint32_t) zi.size());
    if (z.size() > 1)
      off += (uint32_t) zi.size();
  }
  for (const Bytes &zi : z)
    b.insert(b.end(), zi.begin(), zi.end());
  put32(b, 0);
  seal(b);
  return b;
}
static Bytes good() { return make(kCams, {picture(0, false), picture(1, false), picture(2, true)}); }
// Where the first camera's entry starts in good().
// After the one road's length, rounded up to four, and its two points.
static size_t table_at() { return (((size_t) kFlyHead + 1 + 3) & ~(size_t) 3) + 8; }

static uint16_t g_px[256 * 128];
static FlyWork *g_work = new FlyWork();
static F1Frame frame(int w, int h) {
  F1Frame f;
  f.w = w;
  f.h = h;
  f.px = g_px;
  f.stride = w;
  for (uint16_t &v : g_px)
    v = 0x1234;  // so a pixel left alone shows
  return f;
}
static uint16_t at(const F1Frame &f, int x, int y) { return g_px[y * f.w + x]; }
static bool opens(const Bytes &b) {
  FlyFile f;
  return fly_open(f, b.data(), (uint32_t) b.size());
}
static FlyShow parked(uint32_t now = 0) {
  FlyShow s;
  s.ms = 1000000;
  s.now = now;
  return s;
}

static void test_reads_a_file() {
  const Bytes b = good();
  FlyFile f;
  CHECK(fly_open(f, b.data(), (uint32_t) b.size()));
  CHECK(f.ok());
  CHECK(f.frames == 3);
  CHECK(f.roads == 1);
  CHECK(fly_ms(f) == 180);
  CHECK(fly_frame(f, 0) == 0);
  CHECK(fly_frame(f, 89) == 0);
  CHECK(fly_frame(f, 90) == 1);
  CHECK(fly_frame(f, 180) == 2);
  CHECK(fly_frame(f, 0xFFFFFFFF) == 2);
}

// The picture up is the one for the moment, and the camera stops on the last.
static void test_pictures_in_turn() {
  const Bytes b = good();
  FlyFile file;
  CHECK(fly_open(file, b.data(), (uint32_t) b.size()));
  const uint32_t ms[5] = {0, 89, 90, 180, 600000};
  const int want[5] = {0, 0, 1, 2, 2};
  for (int i = 0; i < 5; i++) {
    F1Frame f = frame(128, 64);
    FlyShow s;
    s.ms = ms[i];
    CHECK(fly_draw(*g_work, file, f, s));
    CHECK(at(f, 5, 5) == plain(10 + want[i]));
    CHECK(at(f, 120, 5) == plain(20 + want[i]));
    CHECK(at(f, 5, 54) == plain(10 + want[i]));
    // Under the picture: black, for the words
    for (int y = 55; y < 64; y++)
      CHECK(at(f, 60, y) == 0);
  }
}

// White light at the top level is white whatever the picture under it, light
// of a color pulls the pixel toward it, more at a higher level, and a pixel
// with no light on it is the picture's own.
static void test_stadium_light() {
  const Bytes b = good();
  FlyFile file;
  CHECK(fly_open(file, b.data(), (uint32_t) b.size()));
  for (uint32_t now : {0u, 1000u, 2945u, 123456u}) {  // the light breathes: at any moment
    F1Frame f = frame(128, 64);
    FlyShow s = parked(now);
    s.light = 0xFFFFFF;
    CHECK(fly_draw(*g_work, file, f, s));
    CHECK(at(f, 15, 42) == 0xFFFF);
    CHECK(at(f, 50, 42) == plain(12));
    s.light = 0xFF0000;
    CHECK(fly_draw(*g_work, file, f, s));
    const int base_r = plain(12) >> 11, base_b = plain(12) & 31;
    const int hi_r = at(f, 15, 42) >> 11, lo_r = at(f, 35, 42) >> 11;
    CHECK(lo_r > base_r);
    CHECK(hi_r > lo_r);
    CHECK((at(f, 15, 42) & 31) < base_b);
    CHECK(at(f, 50, 42) == plain(12));
    CHECK(at(f, 15, 39) == plain(12));
    CHECK(at(f, 15, 45) == plain(12));
  }
}

// Cars show on the road and nowhere else, and they move.
static void test_cars_keep_to_the_road() {
  const Bytes b = good();
  FlyFile file;
  CHECK(fly_open(file, b.data(), (uint32_t) b.size()));
  std::vector<int> first;
  for (uint32_t now : {0u, 450u}) {
    F1Frame f = frame(128, 64);
    CHECK(fly_draw(*g_work, file, f, parked(now)));
    std::vector<int> cars;
    for (int y = 0; y < kFlyH; y++)
      for (int x = 0; x < kFlyW; x++) {
        const bool road = y >= 24 && y <= 30, box = y >= 40 && y <= 44 && x >= 10 && x <= 39;
        if (box)
          continue;
        if (!road)
          CHECK(at(f, x, y) == plain(x < 64 ? 12 : 22));
        else if (at(f, x, y) != plain(kRoad))
          cars.push_back(y * kFlyW + x);
      }
    CHECK(cars.size() >= 20);  // about 50 cars on a road 100 long, a few pixels each
    if (now == 0)
      first = cars;
    else
      CHECK(cars != first);
  }
  // No road in the file: no car anywhere
  const Bytes none = make(kCams, {picture(0, false), picture(1, false), picture(2, true)}, {});
  CHECK(fly_open(file, none.data(), (uint32_t) none.size()));
  CHECK(file.roads == 0);
  F1Frame f = frame(128, 64);
  CHECK(fly_draw(*g_work, file, f, parked(0)));
  for (int x = 0; x < kFlyW; x++)
    CHECK(at(f, x, 27) == plain(kRoad));
}

// The line under the picture, letter by letter from the 5x8 font's table: the
// left words from x 1, the right ones ending a pixel short of the edge.
static bool says(const F1Frame &f, int x, const char *s, uint32_t rgb) {
  for (; *s != '\0'; s++, x += 5)
    for (int r = 0; r < 8; r++)
      for (int k = 0; k < 5; k++) {
        const bool on = kSpleen5x8[*s - kPixelFontFirst][r] & (0x80 >> k);
        if (at(f, x + k, 56 + r) != (on ? f1_565(rgb) : 0))
          return false;
      }
  return true;
}
static void test_words() {
  const Bytes b = good();
  FlyFile file;
  CHECK(fly_open(file, b.data(), (uint32_t) b.size()));
  F1Frame f = frame(128, 64);
  FlyShow s = parked();
  s.left = "NYG @ DAL";
  s.right = "12:30";
  s.left_rgb = 0xFFB000;
  CHECK(fly_draw(*g_work, file, f, s));
  CHECK(f.nt == 0);
  CHECK(says(f, 1, "NYG @ DAL", 0xFFB000));
  CHECK(says(f, 127 - 25, "12:30", 0xFFFFFF));
  CHECK(at(f, 60, 60) == 0);  // between them
  // A letter the font doesn't have
  s.left = "\x01";
  s.right = nullptr;
  CHECK(fly_draw(*g_work, file, f, s));
  CHECK(says(f, 1, "?", 0xFFB000));
  s.left = nullptr;
  CHECK(fly_draw(*g_work, file, f, s));
  for (int y = 55; y < 64; y++)
    for (int x = 0; x < 128; x++)
      CHECK(at(f, x, y) == 0);
}

// A screen narrower than the picture shows its middle.
static void test_narrow_screen() {
  const Bytes b = good();
  FlyFile file;
  CHECK(fly_open(file, b.data(), (uint32_t) b.size()));
  F1Frame f = frame(64, 64);
  CHECK(fly_draw(*g_work, file, f, parked()));
  CHECK(at(f, 31, 5) == plain(12));
  CHECK(at(f, 32, 5) == plain(22));
  // A screen with no room for a picture and its words
  F1Frame tiny = frame(64, 9);
  CHECK(!fly_draw(*g_work, file, tiny, parked()));
  F1Frame none = frame(128, 64);
  none.px = nullptr;
  CHECK(!fly_draw(*g_work, file, none, parked()));
}

static void test_refuses_broken_files() {
  const Bytes b = good();
  CHECK(opens(b));
  FlyFile f;
  CHECK(!fly_open(f, nullptr, 1000));
  CHECK(!f.ok());
  // Cut short anywhere
  for (size_t n = 0; n < b.size(); n += n < 300 ? 1 : 211)
    CHECK(!fly_open(f, b.data(), (uint32_t) n));
  // One wrong bit anywhere
  for (size_t i = 0; i < b.size(); i += i < 300 ? 1 : 199) {
    Bytes c = b;
    c[i] ^= 1 << (i % 8);
    CHECK(!opens(c));
  }
  // Wrong in a way the checksum agrees with
  struct Patch {
    const char *what;
    size_t at;
    int value;
  };
  const size_t tab = table_at();
  const Patch kPatches[] = {
      {"an older file", 3, '1'},
      {"64 wide", 4, 64},
      {"64 tall", 6, 64},
      {"one picture", 8, 1},
      {"no pictures", 8, 0},
      {"401 pictures", 8, 401},
      {"201 roads", 10, 201},
      {"a picture that starts past the end", tab + 8 + 2, 0x7F},
      {"a picture longer than the file", tab + 12 + 2, 0x7F},
  };
  for (const Patch &p : kPatches) {
    Bytes c = b;
    c[p.at] = (uint8_t) p.value;
    c[p.at + 1] = (uint8_t) (p.value >> 8);
    if (p.at == 3)
      c[4] = (uint8_t) kFlyW;  // the name is one byte
    seal(c);
    if (opens(c))
      printf("FAIL: let in %s\n", p.what), failures++;
  }
  // The smallest file there is: one road of two points, two cameras, and
  // pictures of no bytes at its end, so the picture table ends where the
  // checksum starts. One more point claimed than the file holds, or 255 of
  // them, puts the table past the end.
  {
    Bytes t{'G', 'D', 'F', '2'};
    put16(t, kFlyW), put16(t, kFlyH), put16(t, 2), put16(t, 1);
    for (int i = 0; i < 3; i++)
      put16(t, 0);
    t.resize(kFlyHead, 9);
    const size_t len_at = t.size();
    t.push_back(2);
    while (t.size() % 4)
      t.push_back(0);
    for (int v : {-100, 0, 100, 0})
      put16(t, v);
    const uint32_t end = (uint32_t) t.size() + 32;
    for (int i = 0; i < 2; i++) {
      put16(t, 0), put16(t, -10000 + i * 1000), put16(t, 6000), put16(t, 0);
      put32(t, end), put32(t, 0);
    }
    put32(t, 0);
    seal(t);
    CHECK(t.size() == 212 + 8 + 32 + 4);  // 210 of header, the length and a spare byte, two points, two cameras, the checksum
    CHECK(opens(t));
    for (int claimed : {3, 4, 255}) {
      Bytes c = t;
      c[len_at] = (uint8_t) claimed;
      seal(c);
      CHECK(!opens(c));
    }
  }
  // Roads longer end to end than any stadium's: the traffic would take too
  // long to draw. 12 roads of 327.67 units are 3,932; 13 are 4,260.
  {
    std::vector<std::vector<int>> roads(12, std::vector<int>{0, 0, 32767, 0});
    CHECK(opens(make(kCams, {picture(0, false)}, roads)));
    roads.resize(13, std::vector<int>{0, 0, 32767, 0});
    CHECK(!opens(make(kCams, {picture(0, false)}, roads)));
  }
  // More road points than any stadium's, however short the roads: 1,000 are
  // let in (4 roads of 250), 1,001 are not.
  {
    std::vector<int> r250;
    for (int i = 0; i < 250; i++)
      r250.push_back(i), r250.push_back(0);
    std::vector<std::vector<int>> roads(4, r250);
    CHECK(opens(make(kCams, {picture(0, false)}, roads)));
    roads.push_back({0, 0});
    CHECK(!opens(make(kCams, {picture(0, false)}, roads)));
  }
  // 201 roads with room for them all in the file are still too many
  {
    std::vector<std::vector<int>> roads(201, std::vector<int>{0, 0, 100, 100});
    CHECK(!opens(make(kCams, {picture(0, false)}, roads)));
    roads.resize(200);
    CHECK(opens(make(kCams, {picture(0, false)}, roads)));
  }
  // A camera straight above what it looks at
  CHECK(!opens(make({{0, -100, 500}, {0, 0, 500}}, {picture(0, false)})));
  CHECK(opens(make({{0, -100, 500}, {0, 1, 500}}, {picture(0, false)})));
  // Bigger than any file taken, with the right name on it
  {
    Bytes big(kFlyMaxBytes + 1, 0);
    memcpy(big.data(), b.data(), 300);
    seal(big);
    CHECK(!opens(big));
  }
}

// The fewest and the most pictures a file may hold.
static void test_fewest_and_most() {
  const Bytes two = make({kCams[0], kCams[2]}, {picture(0, false), picture(2, true)});
  FlyFile f;
  CHECK(fly_open(f, two.data(), (uint32_t) two.size()));
  CHECK(f.frames == 2 && fly_ms(f) == 90);
  const Bytes most = make(std::vector<Cam>(400, kCams[0]), {picture(3, false)});
  CHECK(fly_open(f, most.data(), (uint32_t) most.size()));
  CHECK(f.frames == 400 && fly_ms(f) == 399 * 90);
  F1Frame fr = frame(128, 64);
  FlyShow s;
  s.ms = 399 * 90;
  CHECK(fly_draw(*g_work, f, fr, s));
  CHECK(g_work->frame == 399);
  CHECK(at(fr, 5, 5) == plain(13));
  CHECK(!opens(make(std::vector<Cam>(401, kCams[0]), {picture(3, false)})));
}

// A picture that doesn't unpack leaves the frame alone, and the next good
// one draws.
static void test_bad_picture() {
  Bytes b = good();
  const size_t tab = table_at();
  const uint32_t off1 = b[tab + 16 + 8] | b[tab + 16 + 9] << 8 | b[tab + 16 + 10] << 16;
  b[off1] = 0x00;  // the second picture is no longer zlib
  seal(b);
  FlyFile file;
  CHECK(fly_open(file, b.data(), (uint32_t) b.size()));
  F1Frame f = frame(128, 64);
  FlyShow s;
  s.ms = 90;
  CHECK(!fly_draw(*g_work, file, f, s));
  CHECK(at(f, 5, 5) == 0x1234);
  CHECK(g_work->frame == -1);
  s.ms = 0;
  CHECK(fly_draw(*g_work, file, f, s));
  CHECK(at(f, 5, 5) == plain(10));
  // A picture of the wrong size: half the bytes
  Bytes half_pic = picture(0, false);
  half_pic.resize(kN);
  const Bytes small = make(kCams, {half_pic});
  CHECK(fly_open(file, small.data(), (uint32_t) small.size()));
  CHECK(!fly_draw(*g_work, file, f, s));
  // And one byte too many: the unpacking stops at the end of its buffer
  // (the address sanitizer build would say if it didn't)
  Bytes long_pic = picture(0, false);
  long_pic.push_back(7);
  const Bytes big = make(kCams, {long_pic});
  CHECK(fly_open(file, big.data(), (uint32_t) big.size()));
  f = frame(128, 64);
  CHECK(!fly_draw(*g_work, file, f, s));
  CHECK(g_work->frame == -1);
  CHECK(at(f, 5, 5) == 0x1234);
}

// Color numbers and light levels past the ends of their tables are brought
// inside them: color 255 draws as 63, level 255 as 15.
static void test_numbers_past_the_end() {
  Bytes p(kN * 2, 0xFF);
  const Bytes b = make(kCams, {p}, {});
  FlyFile file;
  CHECK(fly_open(file, b.data(), (uint32_t) b.size()));
  F1Frame f = frame(128, 64);
  FlyShow s = parked();
  s.light = 0xFFFFFF;
  CHECK(fly_draw(*g_work, file, f, s));
  CHECK(at(f, 64, 20) == 0xFFFF);
  Bytes q(kN * 2, 0);
  for (int i = 0; i < kN; i++)
    q[i] = 0xFF;
  const Bytes c = make(kCams, {q}, {});
  CHECK(fly_open(file, c.data(), (uint32_t) c.size()));
  CHECK(fly_draw(*g_work, file, f, s));
  CHECK(at(f, 64, 20) == plain(63));
}

// Files changed at random with the checksum made right again: each is refused
// or draws. Under the address sanitizer this is the check that a file can't
// make the drawing read or write outside its memory.
static void test_changed_at_random() {
  const Bytes b = good();
  const size_t head = table_at() + 3 * 16;
  uint32_t r = 12345;
  auto next = [&r]() { return r = r * 1664525u + 1013904223u; };
  int let_in = 0;
  for (int i = 0; i < 5000; i++) {
    Bytes c = b;
    const int n = 1 + next() % 3;
    // The last thousand change the packed pictures: the unpacking's own
    // failures, and whatever a picture that still unpacks holds
    for (int k = 0; k < n; k++)
      c[i < 4000 ? next() % head : head + next() % (b.size() - 4 - head)] = (uint8_t) (next() >> 24);
    seal(c);
    FlyFile file;
    if (!fly_open(file, c.data(), (uint32_t) c.size()))
      continue;
    let_in++;
    F1Frame f = frame(128, 64);
    for (uint32_t ms : {0u, 90u, 5000u}) {
      FlyShow s;
      s.ms = ms;
      s.now = next();
      fly_draw(*g_work, file, f, s);
    }
  }
  CHECK(let_in > 1100);  // a change to a color, a road's point or a picture's bytes is still a file
}

int main() {
  test_reads_a_file();
  test_pictures_in_turn();
  test_stadium_light();
  test_cars_keep_to_the_road();
  test_words();
  test_narrow_screen();
  test_refuses_broken_files();
  test_fewest_and_most();
  test_bad_picture();
  test_numbers_past_the_end();
  test_changed_at_random();
  if (failures != 0) {
    printf("%d FAILED\n", failures);
    return 1;
  }
  printf("stadium fly: all passed\n");
  return 0;
}
