// Host tests for the rows a frame sends (components/gameday/picture_rows.h):
// what changed since the frame before, joined into bands, and what the
// Flights looks send from one frame to the next, 200 ms apart as the page
// draws them. Build with `make` in tests/.
#include <cstdlib>
#include <utility>

#include "flights_scene_fixture.h"
#include "flights_board.h"
#include "flights_radar.h"
#include "flights_sky.h"
#include "picture_rows.h"

using namespace fltest;

static uint64_t g_sums[128];
static RowBand g_band[kRowBands];

static int send(const F1Frame &f) { return changed_rows(f.px, f.stride, f.w, f.h, g_sums, g_band); }

// A frame of pixels that differ from row to row and pixel to pixel.
static void noise(uint16_t *px, int n, unsigned seed) {
  srand(seed);
  for (int i = 0; i < n; i++)
    px[i] = (uint16_t) (rand() & 0xFFFF);
}

static void test_bands() {
  static uint16_t px[256 * 64];
  noise(px, 256 * 64, 1);
  memset(g_sums, 0, sizeof(g_sums));

  // The first frame: every row is new, one band over the whole picture
  CHECK(changed_rows(px, 256, 256, 64, g_sums, g_band) == 1);
  CHECK(g_band[0].y0 == 0 && g_band[0].y1 == 63);
  // The same frame again sends nothing
  CHECK(changed_rows(px, 256, 256, 64, g_sums, g_band) == 0);

  // One pixel: its row alone
  px[10 * 256 + 200] ^= 1;
  CHECK(changed_rows(px, 256, 256, 64, g_sums, g_band) == 1);
  CHECK(g_band[0].y0 == 10 && g_band[0].y1 == 10);
  CHECK(changed_rows(px, 256, 256, 64, g_sums, g_band) == 0);

  // Rows 3 and 6, two unchanged rows between: one band. Rows 3 and 8, four
  // between: two.
  px[3 * 256] ^= 1;
  px[6 * 256] ^= 1;
  CHECK(changed_rows(px, 256, 256, 64, g_sums, g_band) == 1);
  CHECK(g_band[0].y0 == 3 && g_band[0].y1 == 6);
  px[3 * 256] ^= 1;
  px[8 * 256] ^= 1;
  CHECK(changed_rows(px, 256, 256, 64, g_sums, g_band) == 2);
  CHECK(g_band[0].y0 == 3 && g_band[0].y1 == 3);
  CHECK(g_band[1].y0 == 8 && g_band[1].y1 == 8);

  // Six rows far apart: four bands, the last reaching the last row
  for (int y : {0, 10, 20, 30, 40, 63})
    px[y * 256 + 5] ^= 0x8000;
  CHECK(changed_rows(px, 256, 256, 64, g_sums, g_band) == kRowBands);
  CHECK(g_band[0].y0 == 0 && g_band[0].y1 == 0);
  CHECK(g_band[2].y0 == 20 && g_band[2].y1 == 20);
  CHECK(g_band[3].y0 == 30 && g_band[3].y1 == 63);

  // Any one pixel anywhere, flipped by any one bit, is seen in its row
  int missed = 0, wrong = 0;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 256; x++) {
      const uint16_t bit = (uint16_t) (1u << ((x + y) % 16));
      px[y * 256 + x] ^= bit;
      if (changed_rows(px, 256, 256, 64, g_sums, g_band) != 1)
        missed++;
      else if (g_band[0].y0 != y || g_band[0].y1 != y)
        wrong++;
      px[y * 256 + x] ^= bit;
      changed_rows(px, 256, 256, 64, g_sums, g_band);
    }
  CHECK(missed == 0);
  CHECK(wrong == 0);

  // Two pixels swapped in a row read as a change
  std::swap(px[20 * 256 + 4], px[20 * 256 + 5]);
  CHECK(changed_rows(px, 256, 256, 64, g_sums, g_band) == 1);
}

static void test_stride_and_odd_width() {
  // A canvas whose rows are wider than the picture: the pixels past w are
  // not the picture's and don't count
  static uint16_t px[70 * 8];
  noise(px, 70 * 8, 2);
  memset(g_sums, 0, sizeof(g_sums));
  CHECK(changed_rows(px, 70, 63, 8, g_sums, g_band) == 1);
  px[2 * 70 + 63] ^= 1;
  px[5 * 70 + 69] ^= 1;
  CHECK(changed_rows(px, 70, 63, 8, g_sums, g_band) == 0);
  // An odd width's last pixel counts
  px[4 * 70 + 62] ^= 1;
  CHECK(changed_rows(px, 70, 63, 8, g_sums, g_band) == 1);
  CHECK(g_band[0].y0 == 4 && g_band[0].y1 == 4);
}

struct Size {
  int w, h;
};
static const Size kSizes[4] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};

// The flight board's picture doesn't move between reads: after its first
// frame, five seconds of frames send nothing (its countdown is a label).
static void test_board_sends_nothing() {
  for (const Size &z : kSizes) {
    Scene sc;
    scene(sc);
    memset(g_sums, 0, sizeof(g_sums));
    F1Frame f = frame(z.w, z.h);
    sc.s.ms = 0;
    fl_board(f, sc.s);
    CHECK(send(f) == 1);
    int sent = 0;
    for (uint32_t ms = 200; ms <= 5000; ms += 200) {
      sc.s.ms = ms;
      fl_board(f, sc.s);
      sent += send(f);
    }
    if (sent != 0)
      printf("  board %dx%d sent %d bands in 5 s\n", z.w, z.h, sent);
    CHECK(sent == 0);
  }
}

// Out the window: only the rows the planes fly in and the bar under the
// words change, so each frame sends those and nothing of the rest.
static void test_sky_sends_flying_rows() {
  const FlSkyRows *rows[4] = {&kFlSky64, &kFlSkyWide, &kFlSkyStrip, &kFlSkySquare};
  for (int i = 0; i < 4; i++) {
    const Size &z = kSizes[i];
    const FlSkyRows &r = *rows[i];
    Scene sc;
    scene(sc);
    memset(g_sums, 0, sizeof(g_sums));
    F1Frame f = frame(z.w, z.h);
    sc.s.ms = 0;
    fl_sky(f, sc.s);
    send(f);
    int sent_rows = 0, frames = 0, outside = 0;
    for (uint32_t ms = 200; ms <= 6000; ms += 200) {
      sc.s.ms = ms;
      fl_sky(f, sc.s);
      const int n = send(f);
      frames++;
      for (int b = 0; b < n; b++) {
        sent_rows += g_band[b].y1 - g_band[b].y0 + 1;
        // The flying rows, or the bar's three rows (fl_sky_bar) and
        // what a band joins between them
        for (int y = g_band[b].y0; y <= g_band[b].y1; y++)
          if (y < r.top && y >= 0)
            outside++;
      }
    }
    const int avg = sent_rows / frames;
    printf("  sky %dx%d: %d of %d rows a frame on average\n", z.w, z.h, avg, z.h);
    CHECK(outside == 0);
    CHECK(sent_rows > 0);
    CHECK(avg * 10 <= z.h * 7);  // well under the whole screen
  }
}

// The radar's sweep turns every frame; what it sends is reported, and is
// never more than the whole screen.
static void test_radar_reports() {
  for (const Size &z : kSizes) {
    Scene sc;
    scene(sc);
    memset(g_sums, 0, sizeof(g_sums));
    F1Frame f = frame(z.w, z.h);
    sc.s.ms = 0;
    fl_radar(f, sc.s);
    send(f);
    int sent_rows = 0, frames = 0;
    for (uint32_t ms = 200; ms <= 6000; ms += 200) {
      sc.s.ms = ms;
      fl_radar(f, sc.s);
      const int n = send(f);
      frames++;
      for (int b = 0; b < n; b++) {
        CHECK(g_band[b].y0 >= 0 && g_band[b].y1 < z.h && g_band[b].y0 <= g_band[b].y1);
        sent_rows += g_band[b].y1 - g_band[b].y0 + 1;
      }
    }
    printf("  radar %dx%d: %d of %d rows a frame on average\n", z.w, z.h, sent_rows / frames, z.h);
  }
}

int main() {
  test_bands();
  test_stride_and_odd_width();
  test_board_sends_nothing();
  test_sky_sends_flying_rows();
  test_radar_reports();
  printf("test_picture_rows: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
