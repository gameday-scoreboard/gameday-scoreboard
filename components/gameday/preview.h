// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The preview mode (POST /gameday/preview): a phone app sends a short
// animation as a GDPV file, and the panel plays it over whatever it shows,
// then goes back. Pure, with no ESPHome includes, so the host tests run it.
//
// GDPV, all numbers little endian, a 13-byte header:
//   "GDPV", version 1 (one byte), width u16, height u16, frame count u16,
//   frame time in ms u16, then every frame as RGB565, width x height x 2 bytes.
// The width and height must be the panel's own (64x64 for one panel,
// 128x64 for two), so a frame goes on the screen as it is.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "psram.h"

namespace espn {

constexpr size_t kGdpvHeaderBytes = 13;
// 15 frames at 128x64, 31 at 64x64. Held in PSRAM only while one plays.
constexpr size_t kPreviewMaxBytes = 256 * 1024;
// Faster than the panel redraws gains nothing.
constexpr uint16_t kPreviewMinFrameMs = 20;
constexpr int kPreviewMinSeconds = 5;
constexpr int kPreviewMaxSeconds = 60;
constexpr int kPreviewDefaultSeconds = 30;

struct GdpvInfo {
  uint16_t w{0};
  uint16_t h{0};
  uint16_t frames{0};
  uint16_t frame_ms{0};
  size_t frame_bytes() const { return (size_t) this->w * this->h * 2; }
};

inline uint16_t gdpv_u16(const uint8_t *p) { return (uint16_t) (p[0] | (p[1] << 8)); }

// Checks a whole GDPV body against the panel's size. True when it plays;
// otherwise err holds what to tell the owner. data may be null when the
// body wasn't kept (past kPreviewMaxBytes, or it broke off).
inline bool gdpv_check(const uint8_t *data, size_t size, uint16_t panel_w, uint16_t panel_h, GdpvInfo &out,
                       char *err, size_t err_size) {
  out = GdpvInfo{};
  if (size > kPreviewMaxBytes) {
    snprintf(err, err_size, "That preview is too big; it can be up to 256 KB.");
    return false;
  }
  if (data == nullptr || size < kGdpvHeaderBytes || std::memcmp(data, "GDPV", 4) != 0) {
    snprintf(err, err_size, "That isn't a preview file.");
    return false;
  }
  if (data[4] != 1) {
    snprintf(err, err_size, "That preview needs newer firmware on the panel.");
    return false;
  }
  GdpvInfo in;
  in.w = gdpv_u16(data + 5);
  in.h = gdpv_u16(data + 7);
  in.frames = gdpv_u16(data + 9);
  in.frame_ms = gdpv_u16(data + 11);
  if (in.frames == 0 || in.w == 0 || in.h == 0) {
    snprintf(err, err_size, "That preview has no frames.");
    return false;
  }
  if (in.frame_ms < kPreviewMinFrameMs) {
    snprintf(err, err_size, "That preview's frames are too fast; %u ms is the least.", (unsigned) kPreviewMinFrameMs);
    return false;
  }
  if (in.w != panel_w || in.h != panel_h) {
    snprintf(err, err_size, "That preview is %ux%u, and this panel is set up for %ux%u.", (unsigned) in.w,
             (unsigned) in.h, (unsigned) panel_w, (unsigned) panel_h);
    return false;
  }
  // Within the 256 KB checked above, so this can't overflow.
  const size_t want = kGdpvHeaderBytes + in.frame_bytes() * in.frames;
  if (size < want) {
    snprintf(err, err_size, "The preview broke off. Try again.");
    return false;
  }
  if (size > want) {
    snprintf(err, err_size, "That preview is longer than its frames.");
    return false;
  }
  out = in;
  return true;
}

// ?seconds=: 5 to 60, 30 when left out or not a number. Out of range is
// brought into range rather than refused.
inline int preview_seconds(const char *arg) {
  if (arg == nullptr || *arg == '\0')
    return kPreviewDefaultSeconds;
  char *end = nullptr;
  const long v = strtol(arg, &end, 10);
  if (end == arg)
    return kPreviewDefaultSeconds;
  if (v < kPreviewMinSeconds)
    return kPreviewMinSeconds;
  if (v > kPreviewMaxSeconds)
    return kPreviewMaxSeconds;
  return (int) v;
}

// Seconds left on a preview that ends at end_ms, rounded up; 0 when over.
inline uint32_t preview_left_s(uint32_t end_ms, uint32_t now_ms) {
  const int32_t left = (int32_t) (end_ms - now_ms);
  return left <= 0 ? 0 : ((uint32_t) left + 999) / 1000;
}

// The state's "preview" object while one plays: {"on":true,"left":22}.
inline void preview_json(char *out, size_t size, uint32_t left_s) {
  snprintf(out, size, "{\"on\":true,\"left\":%u}", (unsigned) left_s);
}

// The frame to show ms after the preview started, looping.
inline uint16_t preview_frame_at(const GdpvInfo &info, uint32_t ms) {
  if (info.frames == 0 || info.frame_ms == 0)
    return 0;
  return (uint16_t) ((ms / info.frame_ms) % info.frames);
}

// The block for a body: PSRAM only, and null when there's no room, so a
// panel short of PSRAM refuses the preview instead of aborting the way
// psram_alloc() does (internal RAM never has a block this big to fall back
// on). It starts on a 16-byte boundary: ESP-IDF's plain heap_caps_malloc
// gives only 4 (glibc's malloc gives 16, so the host test alone can't
// tell). psram_free() frees it, on the panel and the host. Tests set
// preview_alloc_fail to see the refusal.
constexpr size_t kPreviewAlign = 16;
inline bool preview_alloc_fail = false;
inline void *preview_alloc(size_t size) {
  if (preview_alloc_fail)
    return nullptr;
#ifdef ESP_PLATFORM
  return heap_caps_aligned_alloc(kPreviewAlign, size, MALLOC_CAP_SPIRAM);
#else
  // aligned_alloc wants a whole number of alignments.
  return aligned_alloc(kPreviewAlign, (size + kPreviewAlign - 1) / kPreviewAlign * kPreviewAlign);
#endif
}

// A GDPV body as it arrives in pieces, in one 16-byte aligned PSRAM block
// (preview_alloc). The body starts 3 bytes in, so the pixels after the
// 13-byte header start on a 16-byte boundary and LVGL can draw each frame
// in place.
class PreviewBody {
 public:
  PreviewBody() = default;
  PreviewBody(const PreviewBody &) = delete;
  PreviewBody &operator=(const PreviewBody &) = delete;
  ~PreviewBody() { this->reset(); }

  void reset() {
    if (this->block_ != nullptr)
      psram_free(this->block_);
    this->block_ = nullptr;
    this->total_ = 0;
    this->got_ = 0;
    this->no_room_ = false;
  }
  // A piece of a body of total bytes at index. Index 0 starts over. Past
  // kPreviewMaxBytes nothing is kept; a piece out of order drops the body.
  void add(const uint8_t *piece, size_t len, size_t index, size_t total) {
    if (index == 0) {
      this->reset();
      this->total_ = total;
      if (total == 0 || total > kPreviewMaxBytes)
        return;
      this->block_ = static_cast<uint8_t *>(preview_alloc(total + kPad));
      this->no_room_ = this->block_ == nullptr;
    }
    if (this->block_ == nullptr)
      return;
    if (index != this->got_ || total != this->total_ || len > total - this->got_) {
      this->reset();
      return;
    }
    std::memcpy(this->block_ + kPad + this->got_, piece, len);
    this->got_ += len;
  }
  // The body so far, or null when none is kept.
  const uint8_t *data() const { return this->block_ == nullptr ? nullptr : this->block_ + kPad; }
  size_t size() const { return this->got_; }
  // What the request said it would send.
  size_t total() const { return this->total_; }
  // The last body found no PSRAM block big enough.
  bool no_room() const { return this->no_room_; }
  // A body started and not finished: an upload that broke off leaves this,
  // as the web server then never calls handleRequest for it.
  bool partial() const { return this->block_ != nullptr && this->got_ < this->total_; }
  // Frame i of a checked body.
  const uint8_t *frame(const GdpvInfo &info, uint16_t i) const {
    return this->data() + kGdpvHeaderBytes + info.frame_bytes() * i;
  }
  void swap(PreviewBody &o) {
    std::swap(this->block_, o.block_);
    std::swap(this->total_, o.total_);
    std::swap(this->got_, o.got_);
    std::swap(this->no_room_, o.no_room_);
  }

 protected:
  static constexpr size_t kPad = 3;  // 3 + 13 = 16
  uint8_t *block_{nullptr};
  size_t total_{0};
  size_t got_{0};
  bool no_room_{false};
};

// Why the body kept for a request of length bytes can't be checked, or
// null when it is all there. The web server hands a body to handleBody
// only when its Content-Type is something other than a form, so a request
// sent as a form (or with none) arrives with nothing kept, and saying it
// broke off would only invite a retry that fails the same way. A body
// kept from an earlier request is a different total.
inline const char *preview_body_missing(const PreviewBody &body, size_t length) {
  if (body.data() == nullptr || body.total() != length)
    return "The panel didn't get a preview file.";
  if (body.size() != length)
    return "The preview broke off. Try again.";
  return nullptr;
}

}  // namespace espn
