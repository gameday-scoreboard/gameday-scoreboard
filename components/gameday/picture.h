// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The owner's own pictures, PNG or GIF. Up to four are kept in the settings
// flash. They show three ways: as a card between games (the next one each
// turn, every few minutes), on the Pictures page (one kept on, or each in
// turn, as a picture frame), and "Show now" over whatever is up. A GIF
// animates. Nothing shows until one is uploaded. The rules, pure, with no
// ESPHome includes, so the host tests and the fuzzer run them.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "gif.h"

namespace espn {

constexpr int kPicSlots = 4;
constexpr size_t kPicMaxBytes = 64 * 1024;
// A picture never leaves less than this free in the settings flash, so the
// panel's own settings always have room.
constexpr size_t kPicFlashReserve = 128 * 1024;
// Up to the biggest screen: a 256x64 strip or a 128x128 square, 32 KB of
// RGB565 in PSRAM while one is up.
constexpr int kPicMaxW = 256;
constexpr int kPicMaxH = 128;
constexpr int kPicMaxPixels = 128 * 128;
// A GIF longer than this is refused: its frames are decoded once at upload
// to check it, on the web server's task.
constexpr uint32_t kPicMaxFrames = 300;
constexpr int kPicEveryMin = 3;               // minutes between the card's turns, until the owner picks
constexpr uint32_t kPicPageMs = 10 * 1000;    // a picture's time on the board, until the owner picks
constexpr uint32_t kPicMaxPageMs = 30 * 1000;  // a GIF plays through once, up to this or its own time

// How often the card comes up between games, the owner's pick.
inline bool pic_every_ok(int m) { return m == 1 || m == 3 || m == 5 || m == 10; }

// A picture's own settings, in PicInfo's spare byte: the low three bits its
// time on screen (kPicTimes, 0 is the 10 s every picture had before), and
// kPicSkipBetween when it stays out of the card between games.
constexpr uint8_t kPicTimeMask = 7;
constexpr uint8_t kPicSkipBetween = 0x80;
inline constexpr uint8_t kPicTimes[] = {10, 5, 20, 30, 60};  // seconds
constexpr int kPicTimeN = sizeof(kPicTimes);
// The index of a time in seconds, -1 for one not offered.
inline int pic_time_index(int secs) {
  for (int i = 0; i < kPicTimeN; i++)
    if (kPicTimes[i] == secs)
      return i;
  return -1;
}

enum class PicKind : uint8_t { NONE = 0, PNG = 1, GIF = 2 };

// What the panel keeps about a stored picture, in its own small blob.
struct PicInfo {
  uint8_t kind{0};  // PicKind
  uint8_t flags{0};  // the time and kPicSkipBetween above; 0 in a picture saved before them
  uint16_t w{0}, h{0};
  uint16_t frames{0};
  uint32_t bytes{0};
  uint32_t loop_ms{0};  // one pass of a GIF, 0 for a still picture
  uint32_t id{0};       // changes with each upload, for the apps' caches
};
// PictureCard's setup erases a picture whose PicInfo has another size.
static_assert(sizeof(PicInfo) == 20,
              "PicInfo is saved: a new size needs a new preference key or a migration, not a new number");

inline uint32_t pic_time_ms(const PicInfo &p) {
  const int i = p.flags & kPicTimeMask;
  return (uint32_t) (i < kPicTimeN ? kPicTimes[i] : kPicTimes[0]) * 1000u;
}
inline bool pic_between(const PicInfo &p) { return (p.flags & kPicSkipBetween) == 0; }

// The panel's own picture settings, kept beside the pictures (gd_pics "c"):
// how often the card comes up, the picture kept on the Pictures page, and
// which device page cards the owner hid. All zero is how a panel starts.
struct PicPrefs {
  uint8_t every{0};   // minutes between the card's turns, 0 for kPicEveryMin
  uint8_t pinned{0};  // the slot kept on the Pictures page plus one, 0 for each in turn
  uint8_t page{0};    // 1: Pictures picked under Showing, so it comes back after a restart
  uint8_t spare{0};
  uint32_t hidden{0};  // the device page's cards hidden, a bit each (firmware/web/app.js HIDE_CARDS)
};
static_assert(sizeof(PicPrefs) == 8,
              "PicPrefs is saved: a new size needs a new preference key or a migration, not a new number");
inline int pic_every(const PicPrefs &p) { return pic_every_ok(p.every) ? p.every : kPicEveryMin; }

struct PicCheck {
  PicInfo info;
  std::string error;  // empty when the file is good, else said to the owner
};

inline const char *pic_kind_name(PicKind k) {
  switch (k) {
    case PicKind::PNG:
      return "png";
    case PicKind::GIF:
      return "gif";
    default:
      return "";
  }
}

inline const char *pic_mime(PicKind k) { return k == PicKind::GIF ? "image/gif" : "image/png"; }

inline PicKind pic_sniff(const uint8_t *data, size_t size) {
  static const uint8_t kPng[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  if (size >= 8 && std::memcmp(data, kPng, 8) == 0)
    return PicKind::PNG;
  if (size >= 6 && (std::memcmp(data, "GIF87a", 6) == 0 || std::memcmp(data, "GIF89a", 6) == 0))
    return PicKind::GIF;
  return PicKind::NONE;
}

inline std::string pic_too_big_text() { return "Pictures can be up to 256 by 64 or 128 by 128 pixels."; }
inline bool pic_size_ok(uint32_t w, uint32_t h) {
  return w <= (uint32_t) kPicMaxW && h <= (uint32_t) kPicMaxH && w * h <= (uint32_t) kPicMaxPixels;
}

// Checks an upload before it is kept. A PNG's size comes from its header
// (PictureCard::add() then decodes it once with pngle, which the host
// tests don't have); a GIF is played through once, every frame decoded, so
// a broken one never reaches the board.
inline PicCheck pic_check(const uint8_t *data, size_t size) {
  PicCheck out;
  if (size == 0) {
    out.error = "That file is empty.";
    return out;
  }
  if (size > kPicMaxBytes) {
    out.error = "That file is too big; a picture can be up to 64 KB.";
    return out;
  }
  const PicKind kind = pic_sniff(data, size);
  out.info.kind = (uint8_t) kind;
  out.info.bytes = (uint32_t) size;
  if (kind == PicKind::PNG) {
    // The IHDR chunk comes first: length, "IHDR", width, height.
    if (size < 24 || std::memcmp(data + 12, "IHDR", 4) != 0) {
      out.error = "That PNG file is damaged.";
      return out;
    }
    const uint32_t w = ((uint32_t) data[16] << 24) | (data[17] << 16) | (data[18] << 8) | data[19];
    const uint32_t h = ((uint32_t) data[20] << 24) | (data[21] << 16) | (data[22] << 8) | data[23];
    if (w == 0 || h == 0) {
      out.error = "That PNG file is damaged.";
      return out;
    }
    if (!pic_size_ok(w, h)) {
      out.error = pic_too_big_text();
      return out;
    }
    out.info.w = (uint16_t) w;
    out.info.h = (uint16_t) h;
    out.info.frames = 1;
    return out;
  }
  if (kind != PicKind::GIF) {
    out.error = "Pictures can be PNG or GIF files.";
    return out;
  }
  GifPlayer gif;
  if (!gif.open(data, size)) {
    out.error = "That GIF file is damaged.";
    return out;
  }
  if (!pic_size_ok(gif.width(), gif.height())) {
    out.error = pic_too_big_text();
    return out;
  }
  PsVector<uint16_t> canvas((size_t) gif.width() * gif.height());
  uint32_t frames = 0, loop_ms = 0;
  while (true) {
    const int32_t ms = gif.next(canvas.data());
    if (ms < 0) {
      out.error = "That GIF file is damaged.";
      return out;
    }
    if (gif.looped())
      break;
    frames++;
    loop_ms += (uint32_t) ms;
    if (frames > kPicMaxFrames) {
      out.error = "That GIF has too many frames; it can have up to 300.";
      return out;
    }
  }
  out.info.w = gif.width();
  out.info.h = gif.height();
  out.info.frames = (uint16_t) frames;
  out.info.loop_ms = loop_ms;
  return out;
}

// How long a picture stays up: a still picture its own time, a GIF whole
// passes until that time is up, and at most kPicMaxPageMs or its own time.
inline uint32_t pic_page_ms(const PicInfo &p) {
  const uint32_t time = pic_time_ms(p);
  if (p.loop_ms == 0)
    return time;
  uint32_t ms = p.loop_ms;
  // Short loops play whole passes until the time is up.
  while (ms < time)
    ms += p.loop_ms;
  const uint32_t most = time > kPicMaxPageMs ? time : kPicMaxPageMs;
  return ms > most ? most : ms;
}

// The scale the board draws a picture at, in LVGL's 256ths: smaller when it
// is bigger than the space it has (a 128-wide picture on one 64x64 panel,
// a 128x128 one on a 256x64 strip), so all of it shows; else as it is.
inline int pic_scale(int pic_w, int display_w, int pic_h = 0, int display_h = 0) {
  int s = 256;
  if (pic_w > display_w)
    s = display_w * 256 / pic_w;
  if (pic_h > 0 && display_h > 0 && pic_h > display_h && display_h * 256 / pic_h < s)
    s = display_h * 256 / pic_h;
  return s < 1 ? 1 : s;
}

// The next stored picture after slot `after` (-1 for the first), or -1.
// between: only those that play between games.
inline int pic_next_slot(const PicInfo *slots, int after, bool between = false) {
  for (int i = 1; i <= kPicSlots; i++) {
    const int s = ((after < 0 ? -1 : after) + i + kPicSlots) % kPicSlots;
    if (slots[s].kind != (uint8_t) PicKind::NONE && (!between || pic_between(slots[s])))
      return s;
  }
  return -1;
}

// The slot an upload goes to: the first free one, or -1 when all are taken.
inline int pic_free_slot(const PicInfo *slots) {
  for (int i = 0; i < kPicSlots; i++)
    if (slots[i].kind == (uint8_t) PicKind::NONE)
      return i;
  return -1;
}

// Whether a file of `bytes` fits in the settings flash, given what is free
// there now (the slot's old picture, if it replaces one, already counted
// as free). NVS writes the new copy before it erases the old, so the room
// is checked against what is free now.
inline bool pic_fits(size_t bytes, size_t flash_free) {
  // Each 32-byte NVS entry holds 32 bytes of a blob; a blob's chunk headers
  // and page ends take about one entry in a hundred more.
  const size_t need = bytes + bytes / 100 + 256;
  return flash_free >= need && flash_free - need >= kPicFlashReserve;
}

// The biggest file pic_fits() takes, up to kPicMaxBytes; 0 for none.
inline size_t pic_room(size_t flash_free) {
  if (flash_free <= kPicFlashReserve + 256)
    return 0;
  // Down from what fits with no chunk headers at all: at most free / 100 steps.
  size_t bytes = flash_free - kPicFlashReserve - 256;
  if (bytes > kPicMaxBytes)
    bytes = kPicMaxBytes;
  while (bytes > 0 && !pic_fits(bytes, flash_free))
    bytes--;
  return bytes;
}

}  // namespace espn
