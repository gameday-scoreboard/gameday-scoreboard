// Host tests for the PNG decoder the firmware builds with
// (components/gameday/pngle), built with the address sanitizer, which stops on
// a write past an array. Each picture is made here, byte by byte, with a
// background color chunk. pngle's name for that chunk is "BKGD" where the PNG
// standard's is "bKGD", so it skips a real one as unknown and reads only a
// misspelled one; both are here.
// Build with `make` in tests/.
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "pngle.h"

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

using Bytes = std::vector<uint8_t>;
using Pixel = std::array<uint8_t, 4>;

static void add(Bytes &to, const Bytes &more) { to.insert(to.end(), more.begin(), more.end()); }

static Bytes be32(uint32_t v) {
  return {(uint8_t) (v >> 24), (uint8_t) (v >> 16), (uint8_t) (v >> 8), (uint8_t) v};
}

static uint32_t crc32(const Bytes &d) {
  uint32_t c = 0xFFFFFFFF;
  for (uint8_t b : d) {
    c ^= b;
    for (int i = 0; i < 8; i++)
      c = (c >> 1) ^ (c & 1 ? 0xEDB88320 : 0);
  }
  return ~c;
}

static void add_chunk(Bytes &png, const std::string &type, const Bytes &data) {
  Bytes body(type.begin(), type.end());
  add(body, data);
  add(png, be32((uint32_t) data.size()));
  add(png, body);
  add(png, be32(crc32(body)));
}

// Uncompressed zlib data
static Bytes stored(const Bytes &d) {
  const auto n = (uint16_t) d.size();
  Bytes z = {0x78, 0x01, 0x01, (uint8_t) n, (uint8_t) (n >> 8), (uint8_t) ~n, (uint8_t) (~n >> 8)};
  add(z, d);
  uint32_t a = 1, b = 0;
  for (uint8_t v : d) {
    a = (a + v) % 65521;
    b = (b + a) % 65521;
  }
  add(z, be32(b << 16 | a));
  return z;
}

// A PNG two pixels wide and one tall; row is its two pixels as the file holds them.
static Bytes png(const char *background_name, uint8_t depth, uint8_t color_type, const Bytes &palette, const Bytes &background,
                 const Bytes &row) {
  Bytes out = {137, 'P', 'N', 'G', 13, 10, 26, 10};
  Bytes ihdr = be32(2);
  add(ihdr, be32(1));
  add(ihdr, {depth, color_type, 0, 0, 0});
  add_chunk(out, "IHDR", ihdr);
  if (!palette.empty())
    add_chunk(out, "PLTE", palette);
  add_chunk(out, background_name, background);
  Bytes line = {0};  // no filter
  add(line, row);
  add_chunk(out, "IDAT", stored(line));
  add_chunk(out, "IEND", {});
  return out;
}

static void on_draw(pngle_t *p, uint32_t, uint32_t, uint32_t, uint32_t, const uint8_t rgba[4]) {
  static_cast<std::vector<Pixel> *>(pngle_get_user_data(p))->push_back({rgba[0], rgba[1], rgba[2], rgba[3]});
}

// The pixels drawn, left to right. Empty when the decoder refuses the file.
static std::vector<Pixel> decode(Bytes file) {
  std::vector<Pixel> drawn;
  pngle_t *p = pngle_new();
  pngle_set_user_data(p, &drawn);
  pngle_set_draw_callback(p, on_draw);
  const int fed = pngle_feed(p, file.data(), file.size());
  if (fed != (int) file.size()) {
    printf("pngle: %s\n", pngle_error(p));
    drawn.clear();
  }
  pngle_destroy(p);
  return drawn;
}

static void test_background_chunk(const char *name) {
  const std::vector<Pixel> solid = {{10, 20, 30, 255}, {40, 50, 60, 255}};
  const Bytes rgb_background = {0, 1, 0, 2, 0, 3};
  // RGB and RGBA: three values, six bytes
  CHECK(decode(png(name, 8, 2, {}, rgb_background, {10, 20, 30, 40, 50, 60})) == solid);
  CHECK(decode(png(name, 8, 6, {}, rgb_background, {10, 20, 30, 255, 40, 50, 60, 128})) ==
        (std::vector<Pixel>{{10, 20, 30, 255}, {40, 50, 60, 128}}));
  // The same at 16 bits a channel (257 times the 8-bit value)
  CHECK(decode(png(name, 16, 2, {}, rgb_background, {10, 10, 20, 20, 30, 30, 40, 40, 50, 50, 60, 60})) == solid);
  // One value: gray, gray with alpha, and a palette index
  CHECK(decode(png(name, 8, 0, {}, {0, 5}, {10, 20})) == (std::vector<Pixel>{{10, 10, 10, 255}, {20, 20, 20, 255}}));
  CHECK(decode(png(name, 8, 4, {}, {0, 5}, {10, 255, 20, 128})) == (std::vector<Pixel>{{10, 10, 10, 255}, {20, 20, 20, 128}}));
  CHECK(decode(png(name, 8, 3, {10, 20, 30, 40, 50, 60}, {1}, {0, 1})) == solid);
}

// A background color ahead of the header chunk, before the decoder knows the
// bit depth: refused, where it used to divide by zero.
static void test_background_before_header() {
  const Bytes signature = {137, 'P', 'N', 'G', 13, 10, 26, 10};
  Bytes file = signature;
  add_chunk(file, "BKGD", {0, 1, 0, 2, 0, 3});
  const Bytes rest = png("bKGD", 8, 2, {}, {0, 1, 0, 2, 0, 3}, {10, 20, 30, 40, 50, 60});
  file.insert(file.end(), rest.begin() + signature.size(), rest.end());
  pngle_t *p = pngle_new();
  CHECK(pngle_feed(p, file.data(), file.size()) < 0);
  CHECK(std::string(pngle_error(p)) == "No IHDR chunk is found");
  pngle_destroy(p);
}

int main() {
  test_background_chunk("bKGD");
  test_background_chunk("BKGD");
  test_background_before_header();
  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
