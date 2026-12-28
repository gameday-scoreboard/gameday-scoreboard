// Host tests for frame_rows.h: which rows of a page's canvas changed since
// its last frame, so the golf and F1 pages send the panel only those. The
// pictures are made here and changed by hand, so each expected band is the
// rows this test wrote to.
// Build with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <vector>

#include "frame_rows.h"

using espn::FrameBand;
using espn::FrameRows;
using espn::frame_rows_changed;
using espn::frame_rows_reset;
using espn::kFrameRowsMax;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

#define CHECK_BAND(expr, a, z)                                                                    \
  do {                                                                                            \
    const FrameBand got_ = (expr);                                                                \
    checks++;                                                                                     \
    if (got_.y0 != (a) || got_.y1 != (z)) {                                                       \
      failures++;                                                                                 \
      printf("FAIL %s:%d: band %d..%d, wanted %d..%d\n", __FILE__, __LINE__, got_.y0, got_.y1, a, z); \
    }                                                                                             \
  } while (0)

// A picture with a pattern in every pixel, so no two rows are alike.
static std::vector<uint16_t> picture(int stride, int h) {
  std::vector<uint16_t> px((size_t) stride * h);
  for (size_t i = 0; i < px.size(); i++)
    px[i] = (uint16_t) (i * 2654435761u >> 16);
  return px;
}

int main() {
  // 256 x 64, the long strip: the first frame counts every row, the same
  // frame again counts none
  {
    const int w = 256, h = 64;
    std::vector<uint16_t> px = picture(w, h);
    FrameRows f;
    FrameBand b = frame_rows_changed(f, px.data(), w, w, h);
    CHECK(b.any());
    CHECK_BAND(b, 0, 63);
    b = frame_rows_changed(f, px.data(), w, w, h);
    CHECK(!b.any());
    b = frame_rows_changed(f, px.data(), 0, w, h);  // stride 0 means w
    CHECK(!b.any());

    // One pixel at the far right of row 40
    px[(size_t) 40 * w + 255] ^= 1;
    b = frame_rows_changed(f, px.data(), w, w, h);
    CHECK_BAND(b, 40, 40);
    CHECK(!frame_rows_changed(f, px.data(), w, w, h).any());

    // Rows 3 and 60 changed: the band covers what lies between
    px[(size_t) 3 * w + 0] ^= 0x8000;
    px[(size_t) 60 * w + 128] ^= 0x0001;
    b = frame_rows_changed(f, px.data(), w, w, h);
    CHECK_BAND(b, 3, 60);

    // A whole row swapped for black, and back
    std::vector<uint16_t> keep(px.begin() + 10 * w, px.begin() + 11 * w);
    memset(px.data() + 10 * w, 0, sizeof(uint16_t) * w);
    CHECK_BAND(frame_rows_changed(f, px.data(), w, w, h), 10, 10);
    memcpy(px.data() + 10 * w, keep.data(), sizeof(uint16_t) * w);
    CHECK_BAND(frame_rows_changed(f, px.data(), w, w, h), 10, 10);
    CHECK(!frame_rows_changed(f, px.data(), w, w, h).any());

    // Reset: every row again
    frame_rows_reset(f);
    CHECK_BAND(frame_rows_changed(f, px.data(), w, w, h), 0, 63);
  }

  // Two pixels side by side swapped, the pair one 32-bit word: still seen
  {
    const int w = 128, h = 64;
    std::vector<uint16_t> px = picture(w, h);
    FrameRows f;
    frame_rows_changed(f, px.data(), w, w, h);
    uint16_t t = px[(size_t) 20 * w + 6];
    px[(size_t) 20 * w + 6] = px[(size_t) 20 * w + 7];
    px[(size_t) 20 * w + 7] = t;
    CHECK_BAND(frame_rows_changed(f, px.data(), w, w, h), 20, 20);
  }

  // An all black screen, then one dot (the F1 page between sessions is
  // black canvas under its labels)
  {
    const int w = 128, h = 128;
    std::vector<uint16_t> px((size_t) w * h, 0);
    FrameRows f;
    CHECK_BAND(frame_rows_changed(f, px.data(), w, w, h), 0, 127);
    CHECK(!frame_rows_changed(f, px.data(), w, w, h).any());
    px[(size_t) 127 * w + 0] = 0xF800;
    CHECK_BAND(frame_rows_changed(f, px.data(), w, w, h), 127, 127);
    px[(size_t) 127 * w + 0] = 0;
    px[(size_t) 0 * w + 127] = 0x07E0;
    CHECK_BAND(frame_rows_changed(f, px.data(), w, w, h), 0, 127);
  }

  // A single panel drawing the left 64 columns of a 128 wide canvas:
  // only the drawn columns count, the right half is never read
  {
    const int stride = 128, w = 64, h = 64;
    std::vector<uint16_t> px = picture(stride, h);
    FrameRows f;
    frame_rows_changed(f, px.data(), stride, w, h);
    px[(size_t) 5 * stride + 100] ^= 0xFFFF;  // right half: not part of the picture
    CHECK(!frame_rows_changed(f, px.data(), stride, w, h).any());
    px[(size_t) 5 * stride + 63] ^= 0xFFFF;  // the last drawn column
    CHECK_BAND(frame_rows_changed(f, px.data(), stride, w, h), 5, 5);
  }

  // An odd width reads the last pixel alone
  {
    const int w = 3, h = 2;
    uint16_t px[6] = {1, 2, 3, 4, 5, 6};
    FrameRows f;
    frame_rows_changed(f, px, w, w, h);
    px[5] = 7;
    CHECK_BAND(frame_rows_changed(f, px, w, w, h), 1, 1);
  }

  // Taller than the table: the rows past it always count
  {
    const int w = 8, h = kFrameRowsMax + 4;
    std::vector<uint16_t> px = picture(w, h);
    FrameRows f;
    frame_rows_changed(f, px.data(), w, w, h);
    CHECK_BAND(frame_rows_changed(f, px.data(), w, w, h), kFrameRowsMax, h - 1);
  }

  // Nothing to read
  {
    FrameRows f;
    CHECK(!frame_rows_changed(f, nullptr, 8, 8, 8).any());
    uint16_t px[4] = {};
    CHECK(!frame_rows_changed(f, px, 2, 0, 2).any());
    CHECK(!frame_rows_changed(f, px, 2, 2, 0).any());
    // and the table is still unprimed: the first real frame counts every row
    CHECK_BAND(frame_rows_changed(f, px, 2, 2, 2), 0, 1);
  }

  printf("frame_rows: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
