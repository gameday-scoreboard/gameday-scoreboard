// Host tests for the preview mode's GDPV reader (components/gameday/preview.h):
// files built here byte by byte, so each test says exactly what is sent.
// Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "preview.h"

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

// A GDPV file: the header written out byte by byte, then each frame filled
// with its own index so a test can tell frames apart.
static std::vector<uint8_t> gdpv(uint16_t w, uint16_t h, uint16_t frames, uint16_t ms, uint8_t version = 1) {
  std::vector<uint8_t> f = {'G', 'D', 'P', 'V', version,
                            (uint8_t) (w & 0xFF), (uint8_t) (w >> 8),
                            (uint8_t) (h & 0xFF), (uint8_t) (h >> 8),
                            (uint8_t) (frames & 0xFF), (uint8_t) (frames >> 8),
                            (uint8_t) (ms & 0xFF), (uint8_t) (ms >> 8)};
  for (uint16_t i = 0; i < frames; i++)
    f.insert(f.end(), (size_t) w * h * 2, (uint8_t) i);
  return f;
}

static std::string check(const std::vector<uint8_t> &f, uint16_t pw, uint16_t ph, GdpvInfo &info, bool &ok) {
  char err[96] = "";
  ok = gdpv_check(f.empty() ? nullptr : f.data(), f.size(), pw, ph, info, err, sizeof(err));
  return err;
}

static void test_good_files() {
  GdpvInfo info;
  bool ok = false;
  // One panel: two 64x64 frames at 100 ms is 13 + 2 * 8192 bytes.
  auto one = gdpv(64, 64, 2, 100);
  CHECK(one.size() == 16397);
  check(one, 64, 64, info, ok);
  CHECK(ok);
  CHECK(info.w == 64 && info.h == 64 && info.frames == 2 && info.frame_ms == 100);
  CHECK(info.frame_bytes() == 8192);

  // Two wide, a 300-frame-time header field above 255 so both bytes count.
  auto two = gdpv(128, 64, 3, 300);
  check(two, 128, 64, info, ok);
  CHECK(ok);
  CHECK(info.w == 128 && info.frames == 3 && info.frame_ms == 300);

  // The most that fits in 256 KB: 15 frames at 128x64 (245,773 bytes) and
  // 31 at 64x64 (253,965 bytes).
  auto most_wide = gdpv(128, 64, 15, 50);
  CHECK(most_wide.size() == 245773);
  check(most_wide, 128, 64, info, ok);
  CHECK(ok);
  auto most_one = gdpv(64, 64, 31, 50);
  CHECK(most_one.size() == 253965);
  check(most_one, 64, 64, info, ok);
  CHECK(ok);

  // 20 ms is the fastest it takes.
  check(gdpv(64, 64, 1, 20), 64, 64, info, ok);
  CHECK(ok);
}

static void test_refused() {
  GdpvInfo info;
  bool ok = true;
  std::string e;

  // The wrong size for the layout, both ways round.
  e = check(gdpv(128, 64, 1, 100), 64, 64, info, ok);
  CHECK(!ok);
  CHECK(e == "That preview is 128x64, and this panel is set up for 64x64.");
  CHECK(info.frames == 0);  // nothing filled in on a refusal
  e = check(gdpv(64, 64, 1, 100), 128, 64, info, ok);
  CHECK(!ok && e == "That preview is 64x64, and this panel is set up for 128x64.");
  // The plan's first sizes, half height.
  e = check(gdpv(64, 32, 1, 100), 64, 64, info, ok);
  CHECK(!ok && e == "That preview is 64x32, and this panel is set up for 64x64.");

  // Cut off: one byte short, half a frame short, the header alone, part of the header.
  auto f = gdpv(64, 64, 2, 100);
  f.pop_back();
  e = check(f, 64, 64, info, ok);
  CHECK(!ok && e == "The preview broke off. Try again.");
  f.resize(13 + 8192 + 4096);
  e = check(f, 64, 64, info, ok);
  CHECK(!ok && e == "The preview broke off. Try again.");
  f.resize(13);
  e = check(f, 64, 64, info, ok);
  CHECK(!ok && e == "The preview broke off. Try again.");
  f.resize(12);
  e = check(f, 64, 64, info, ok);
  CHECK(!ok && e == "That isn't a preview file.");

  // Longer than its frames.
  f = gdpv(64, 64, 1, 100);
  f.push_back(0);
  e = check(f, 64, 64, info, ok);
  CHECK(!ok && e == "That preview is longer than its frames.");

  // Too big: 16 frames at 128x64 is 262,157 bytes, 13 past 256 KB.
  auto big = gdpv(128, 64, 16, 100);
  CHECK(big.size() == 262157);
  e = check(big, 128, 64, info, ok);
  CHECK(!ok && e == "That preview is too big; it can be up to 256 KB.");
  // A body that big isn't kept, so the size alone refuses it.
  char err[96];
  CHECK(!gdpv_check(nullptr, 262145, 128, 64, info, err, sizeof(err)));
  CHECK(std::string(err) == "That preview is too big; it can be up to 256 KB.");
  // Exactly 256 KB passes the size check and fails on its frames.
  CHECK(!gdpv_check(nullptr, 262144, 128, 64, info, err, sizeof(err)));
  CHECK(std::string(err) == "That isn't a preview file.");

  // Zero frames, and zero width or height.
  e = check(gdpv(64, 64, 0, 100), 64, 64, info, ok);
  CHECK(!ok && e == "That preview has no frames.");
  e = check(gdpv(0, 64, 1, 100), 64, 64, info, ok);
  CHECK(!ok && e == "That preview has no frames.");
  e = check(gdpv(64, 0, 1, 100), 64, 64, info, ok);
  CHECK(!ok && e == "That preview has no frames.");

  // Frames too fast.
  e = check(gdpv(64, 64, 1, 19), 64, 64, info, ok);
  CHECK(!ok && e == "That preview's frames are too fast; 20 ms is the least.");
  e = check(gdpv(64, 64, 1, 0), 64, 64, info, ok);
  CHECK(!ok && e == "That preview's frames are too fast; 20 ms is the least.");

  // Not GDPV: another magic, a PNG, nothing at all.
  f = gdpv(64, 64, 1, 100);
  f[3] = 'X';
  e = check(f, 64, 64, info, ok);
  CHECK(!ok && e == "That isn't a preview file.");
  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 0x0D, 'I', 'H'};
  e = check(png, 64, 64, info, ok);
  CHECK(!ok && e == "That isn't a preview file.");
  e = check({}, 64, 64, info, ok);
  CHECK(!ok && e == "That isn't a preview file.");

  // A later version of the format.
  e = check(gdpv(64, 64, 1, 100, 2), 64, 64, info, ok);
  CHECK(!ok && e == "That preview needs newer firmware on the panel.");
  e = check(gdpv(64, 64, 1, 100, 0), 64, 64, info, ok);
  CHECK(!ok && e == "That preview needs newer firmware on the panel.");

  // A short error buffer cuts the reason, never overruns.
  char tiny[8];
  memset(tiny, 'z', sizeof(tiny));
  auto wrong = gdpv(128, 64, 1, 100);
  CHECK(!gdpv_check(wrong.data(), wrong.size(), 64, 64, info, tiny, sizeof(tiny)));
  CHECK(std::string(tiny) == "That pr");
}

static void test_seconds() {
  CHECK(preview_seconds(nullptr) == 30);
  CHECK(preview_seconds("") == 30);
  CHECK(preview_seconds("abc") == 30);
  CHECK(preview_seconds("45") == 45);
  CHECK(preview_seconds("5") == 5);
  CHECK(preview_seconds("60") == 60);
  CHECK(preview_seconds("4") == 5);
  CHECK(preview_seconds("0") == 5);
  CHECK(preview_seconds("-3") == 5);
  CHECK(preview_seconds("61") == 60);
  CHECK(preview_seconds("99999999999999999999") == 60);
  CHECK(preview_seconds("12s") == 12);
}

static void test_clock() {
  // Rounded up: 22 s left shows 22 right up to the end of that second.
  CHECK(preview_left_s(22000, 0) == 22);
  CHECK(preview_left_s(22000, 1) == 22);
  CHECK(preview_left_s(22000, 1000) == 21);
  CHECK(preview_left_s(22000, 21999) == 1);
  CHECK(preview_left_s(22000, 22000) == 0);
  CHECK(preview_left_s(22000, 30000) == 0);
  // millis() wraps after 49.7 days: 256 ms before the wrap to 500 ms after.
  CHECK(preview_left_s(500, 0xFFFFFF00u) == 1);
  CHECK(preview_left_s(30500, 0xFFFFFF00u) == 31);

  GdpvInfo info;
  info.frames = 3;
  info.frame_ms = 100;
  CHECK(preview_frame_at(info, 0) == 0);
  CHECK(preview_frame_at(info, 99) == 0);
  CHECK(preview_frame_at(info, 100) == 1);
  CHECK(preview_frame_at(info, 299) == 2);
  CHECK(preview_frame_at(info, 300) == 0);  // loops
  CHECK(preview_frame_at(info, 1050) == 1);
  GdpvInfo none;
  CHECK(preview_frame_at(none, 500) == 0);

  char json[40];
  preview_json(json, sizeof(json), 22);
  CHECK(std::string(json) == "{\"on\":true,\"left\":22}");
  preview_json(json, sizeof(json), 60);
  CHECK(std::string(json) == "{\"on\":true,\"left\":60}");
}

static void test_body() {
  auto f = gdpv(64, 64, 2, 100);
  // In three pieces, as the web server hands them over.
  PreviewBody b;
  const size_t cut1 = 1000, cut2 = 9000;
  b.add(f.data(), cut1, 0, f.size());
  b.add(f.data() + cut1, cut2 - cut1, cut1, f.size());
  CHECK(b.size() == cut2 && b.total() == f.size());
  b.add(f.data() + cut2, f.size() - cut2, cut2, f.size());
  CHECK(b.size() == f.size());
  CHECK(memcmp(b.data(), f.data(), f.size()) == 0);
  GdpvInfo info;
  char err[96];
  CHECK(gdpv_check(b.data(), b.size(), 64, 64, info, err, sizeof(err)));
  // Frames start 16-byte aligned (preview_alloc asks for a 16-byte aligned
  // block, and the 3-byte pad lines the pixels up), and hold their own index.
  // glibc's malloc is 16-aligned anyway, so the panel bench is what shows
  // ESP-IDF's.
  CHECK(((uintptr_t) (b.data() - 3)) % 16 == 0);
  CHECK(((uintptr_t) b.frame(info, 0)) % 16 == 0);
  CHECK(((uintptr_t) b.frame(info, 1)) % 16 == 0);
  CHECK(!b.partial() && !b.no_room());
  CHECK(b.frame(info, 0)[0] == 0 && b.frame(info, 0)[8191] == 0);
  CHECK(b.frame(info, 1)[0] == 1 && b.frame(info, 1)[8191] == 1);

  // Swapped into the one playing; the old one is freed with its holder.
  PreviewBody playing;
  playing.swap(b);
  CHECK(b.data() == nullptr && b.size() == 0);
  CHECK(playing.size() == f.size());

  // A piece out of order drops the body: what is left reads as cut off.
  PreviewBody c;
  c.add(f.data(), 100, 0, f.size());
  c.add(f.data() + 200, 100, 200, f.size());
  CHECK(c.data() == nullptr && c.size() == 0);
  c.add(f.data() + 300, 100, 300, f.size());
  CHECK(c.data() == nullptr);
  CHECK(!gdpv_check(c.data(), c.size(), 64, 64, info, err, sizeof(err)));
  CHECK(std::string(err) == "That isn't a preview file.");

  // A new body (index 0) starts over, even after a broken one.
  c.add(f.data(), f.size(), 0, f.size());
  CHECK(c.size() == f.size() && memcmp(c.data(), f.data(), f.size()) == 0);

  // More than the request said it would send drops it too.
  PreviewBody d;
  d.add(f.data(), 100, 0, 150);
  d.add(f.data() + 100, 100, 100, 150);
  CHECK(d.data() == nullptr);

  // Past 256 KB nothing is kept, but the size is known for the reply.
  auto big = gdpv(128, 64, 16, 100);
  PreviewBody e;
  e.add(big.data(), 4096, 0, big.size());
  e.add(big.data() + 4096, 4096, 4096, big.size());
  CHECK(e.data() == nullptr && e.size() == 0 && e.total() == big.size());

  // An empty body keeps nothing.
  PreviewBody z;
  z.add(nullptr, 0, 0, 0);
  CHECK(z.data() == nullptr && z.size() == 0);

  // Partway through, it's partial; that's what a broken-off upload leaves.
  PreviewBody p;
  p.add(f.data(), 4096, 0, f.size());
  CHECK(p.partial() && p.data() != nullptr);
  p.reset();
  CHECK(!p.partial() && p.data() == nullptr);

  // No PSRAM block that big: nothing kept and no abort, and it says why.
  // The largest file the layout takes, 245,773 bytes at 128x64.
  auto most = gdpv(128, 64, 15, 50);
  PreviewBody n;
  preview_alloc_fail = true;
  n.add(most.data(), 4096, 0, most.size());
  n.add(most.data() + 4096, 4096, 4096, most.size());
  preview_alloc_fail = false;
  CHECK(n.data() == nullptr && n.size() == 0 && n.no_room() && !n.partial());
  CHECK(!gdpv_check(n.data(), n.size(), 128, 64, info, err, sizeof(err)));
  // The next body with room clears it.
  n.add(most.data(), most.size(), 0, most.size());
  CHECK(!n.no_room() && n.size() == most.size());
  CHECK(gdpv_check(n.data(), n.size(), 128, 64, info, err, sizeof(err)));
}

// The reason handleRequest gives when the body it kept isn't the request's.
static void test_body_missing() {
  auto f = gdpv(64, 64, 3, 100);
  const std::string none = "The panel didn't get a preview file.";
  const std::string cut = "The preview broke off. Try again.";
  // Sent as a form, or with no Content-Type: handleBody never ran.
  PreviewBody b;
  CHECK(preview_body_missing(b, f.size()) == none);
  CHECK(preview_body_missing(b, 0) == none);
  // An empty body keeps nothing either.
  b.add(nullptr, 0, 0, 0);
  CHECK(preview_body_missing(b, 0) == none);
  // All of it came.
  b.add(f.data(), f.size(), 0, f.size());
  CHECK(preview_body_missing(b, f.size()) == nullptr);
  // It started and stopped short.
  PreviewBody p;
  p.add(f.data(), 4096, 0, f.size());
  CHECK(preview_body_missing(p, f.size()) == cut);
  // What an earlier request left is a different total: this one sent none.
  CHECK(preview_body_missing(p, 20) == none);
}

int main() {
  test_body_missing();
  test_good_files();
  test_refused();
  test_seconds();
  test_clock();
  test_body();
  printf("test_preview: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
