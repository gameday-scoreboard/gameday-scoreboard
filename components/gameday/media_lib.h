// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The media library: the owner's own GIFs and pictures, kept as files in
// the "media" folder of the shared storage area on boards whose flash map
// has one (components/storage). Pure, with no ESPHome includes, so the host
// tests run it; media_store.h keeps the files.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace espn {

constexpr int kLibMax = 200;                  // pictures kept, at most
constexpr int kLibRemoveBatch = 20;           // pictures one save of the list deletes
constexpr size_t kLibMaxBytes = 1024 * 1024;  // one file
// Read from the storage area in one main loop pass while a picture loads
// (MediaStore::load_piece), so no pass holds LittleFS's lock for a whole
// file of up to kLibMaxBytes.
constexpr size_t kLibLoadPiece = 32 * 1024;
constexpr uint32_t kLibMaxFrames = 1500;      // one GIF
constexpr int kLibNameLen = 32;               // with its terminating zero
// Left free in the storage area, so LittleFS always has blocks to move
// files around in (it writes a changed block somewhere new first), and the
// other features that keep files there have room to write.
constexpr size_t kLibReserve = 64 * 1024;

// When a picture plays: its rules, switches kept in LibItem::rules, so more
// than one may be on. A new picture takes turns between games. Each rule
// plays once this build has the code for it: kLibRulesPlayed.
enum LibRule : uint8_t {
  LIB_BETWEEN = 1,  // takes turns between games, as the picture card does
  LIB_WIN = 2,      // after the owner's team wins
  LIB_MORNING = 4,  // takes turns on the morning of a day one of the teams plays
  LIB_TIME = 8,     // at a time of day (tod), once a day
  LIB_DATE = 16,    // takes turns, first, all day on a date (month, day)
  LIB_PIN = 32,     // stays up between games, as the idle screen
};

// The rules this build plays, the only ones a set may turn on. The list
// (GET /gameday/library) sends it as "rules", so a page or an app shows a
// switch only for a rule the panel plays.
constexpr uint8_t kLibRulesPlayed = LIB_BETWEEN;

// One picture in the library, as kept in its index file (media_store.cpp).
struct LibItem {
  uint32_t id{0};  // never 0, never reused while the library lives
  uint8_t kind{0};  // PicKind
  uint8_t rules{LIB_BETWEEN};
  uint8_t keep{1};   // saved but never read: a factory reset erases every picture
  uint8_t month{0};  // LIB_DATE: 1 to 12
  uint8_t day{0};    // LIB_DATE: 1 to 31
  uint8_t spare{0};
  uint16_t tod{0};  // LIB_TIME: minute of the day, 0 to 1439
  uint16_t w{0}, h{0};
  uint16_t frames{0};
  uint16_t spare2{0};
  uint32_t bytes{0};
  uint32_t loop_ms{0};  // one pass of a GIF, 0 for a still picture
  char name[kLibNameLen]{};
};
static_assert(sizeof(LibItem) == 60, "LibItem is saved in the index file: a new size needs a new index version");

// The index file's header: magic, version, count, the next id.
constexpr uint32_t kLibIndexMagic = 0x4C424447;  // "GDBL"
// A new version needs a migration in MediaStore::setup, not only a new
// number: a build that can't read the index starts an empty list, and an
// owner's pictures then wait in the folder, unlisted, as index.bad says.
constexpr uint16_t kLibIndexVersion = 1;
struct LibIndexHead {
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  uint32_t next_id;
  uint32_t spare;
};
static_assert(sizeof(LibIndexHead) == 16, "the index file's header is saved: a new size needs a new index version");

// A name as the owner gave it, cut to fit, with control characters, quotes,
// backslashes and broken UTF-8 dropped (the list goes out as JSON with no
// escaping, and the page shows it as text). A letter of several bytes goes
// in whole or not at all.
inline void lib_set_name(LibItem &it, const char *name) {
  size_t o = 0;
  for (size_t i = 0; name != nullptr && name[i] != '\0';) {
    const unsigned char c = (unsigned char) name[i];
    const size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 && c >= 0xC2 ? 2 : (c & 0xF0) == 0xE0 ? 3
                                  : (c & 0xF8) == 0xF0 && c <= 0xF4  ? 4
                                                                      : 0;
    size_t k = 1;
    while (k < len && ((unsigned char) name[i + k] & 0xC0) == 0x80)
      k++;
    if (len == 0 || k < len) {  // a stray or cut-short byte sequence
      i += k;
      continue;
    }
    if (o + len >= (size_t) kLibNameLen)
      break;
    if (len > 1 || (c >= 0x20 && c != '"' && c != '\\' && c != 0x7F))
      for (k = 0; k < len; k++)
        it.name[o++] = name[i + k];
    i += len;
  }
  it.name[o] = '\0';
  if (o == 0)
    std::strcpy(it.name, "Picture");
}

// What a file of `bytes` may need: LittleFS keeps a file in whole 4 KB
// blocks, plus its metadata pair.
inline size_t lib_need(size_t bytes) { return ((bytes + 4095) / 4096 + 2) * 4096; }

// Room for a file of `bytes` given what the storage area has free.
inline bool lib_fits(size_t bytes, size_t free_bytes) {
  const size_t need = lib_need(bytes);
  return free_bytes >= need && free_bytes - need >= kLibReserve;
}

// An upload that would leave less than this free past the reserve, by the
// library's kept figure, has the area's used space read afresh first. The
// kept figure can drift low between restarts (media_store.h), and this way
// the drift only ever costs a walk of the area, never a file let into an
// area that is full.
constexpr size_t kLibRecheck = 256 * 1024;
inline bool lib_tight(size_t bytes, size_t free_bytes) {
  return free_bytes < lib_need(bytes) + kLibReserve + kLibRecheck;
}

// The bytes of storage area a file of `bytes` takes, as LittleFS counts its
// used space (lfs_fs_size counts every block a walk of the files reaches).
// With this build's 512-byte cache (CONFIG_LITTLEFS_CACHE_SIZE), a file of
// up to 512 bytes is kept inside its folder's metadata and takes no block
// of its own. A bigger one is a chain of 4 KB blocks, and each block after
// the first gives up 4 bytes per pointer back along the chain: one, plus
// one more for each time its number divides by two (lfs_ctz_index in
// joltwallet/littlefs 1.20.3, the LittleFS the storage component builds).
constexpr size_t kLfsBlock = 4096;
constexpr size_t kLfsInlineMax = 512;
inline size_t lib_file_bytes(size_t bytes) {
  if (bytes <= kLfsInlineMax)
    return 0;
  // lfs_ctz_index for the file's last byte: the number of its last block.
  const size_t off = bytes - 1;
  const size_t b = kLfsBlock - 2 * 4;
  size_t i = off / b;
  if (i != 0)
    i = (off - 4 * ((size_t) __builtin_popcount((unsigned) (i - 1)) + 2)) / b;
  return (i + 1) * kLfsBlock;
}

// Each picture's share of its folder's metadata, which LittleFS keeps in
// pairs of blocks that split as the folder fills and go as it empties.
// Measured on a Waveshare panel (12/16): 160 pictures of 48 KB took 10
// blocks more than their files, about 256 bytes each.
constexpr size_t kLibMetaShare = 256;

// How long a library picture stays up: a still picture 10 s, a GIF whole
// passes until 10 s are up, and a long GIF one pass, up to a minute (the
// picture card's own cap is 30 s; the library takes longer GIFs).
constexpr uint32_t kLibPageMs = 10 * 1000;
constexpr uint32_t kLibMaxPageMs = 60 * 1000;
inline uint32_t lib_page_ms(uint32_t loop_ms) {
  if (loop_ms == 0)
    return kLibPageMs;
  uint32_t ms = loop_ms;
  while (ms < kLibPageMs)
    ms += loop_ms;
  return ms > kLibMaxPageMs ? kLibMaxPageMs : ms;
}

// The index of the next picture to take its turn between games after the
// one whose id is `after`, going round the end, or -1 when none takes
// turns. An `after` the list doesn't hold (0, or a picture since deleted)
// starts from the top.
inline int lib_next_turn(const LibItem *items, int n, uint32_t after) {
  int start = -1;
  for (int i = 0; i < n && after != 0; i++)
    if (items[i].id == after) {
      start = i;
      break;
    }
  for (int k = 1; k <= n; k++) {
    const int j = (start + k) % n;
    if (items[j].rules & LIB_BETWEEN)
      return j;
  }
  return -1;
}

// A change to a picture, from POST /gameday/library?set=ID: each field
// only when the request carries it.
struct LibChange {
  const char *name{nullptr};
  bool has_rules{false};
  uint8_t rules{0};
};

// A set's r: a whole number from 0 to 255 in decimal digits, or false (an
// empty value, a sign, a letter, or past a byte).
inline bool lib_parse_rules(const char *s, uint8_t &out) {
  unsigned v = 0;
  int n = 0;
  for (; s[n] != '\0'; n++) {
    if (s[n] < '0' || s[n] > '9' || n == 3)
      return false;
    v = v * 10 + (unsigned) (s[n] - '0');
  }
  if (n == 0 || v > 255)
    return false;
  out = (uint8_t) v;
  return true;
}

// The change on it, or false with the reason for the owner and it as it
// was. A rule this build doesn't play is refused.
inline bool lib_change(LibItem &it, const LibChange &c, const char **why) {
  if (c.has_rules && (c.rules & ~kLibRulesPlayed) != 0) {
    *why = "This panel's firmware doesn't play that rule. Update the panel first.";
    return false;
  }
  if (c.has_rules)
    it.rules = c.rules;
  if (c.name != nullptr)
    lib_set_name(it, c.name);
  return true;
}

// The list's opening (GET /gameday/library), up to "items":[ . The keys are
// the API the apps read: tests/fixtures/api/library.json lists them.
inline int lib_head_json(char *buf, size_t size, bool present, size_t used, size_t total, int w, int h) {
  return snprintf(buf, size,
                  "{\"present\":%s,\"used\":%u,\"total\":%u,\"max\":%u,\"w\":%d,\"h\":%d,\"frames\":%u,"
                  "\"rules\":%u,\"items\":[",
                  present ? "true" : "false", (unsigned) used, (unsigned) total, (unsigned) kLibMaxBytes, w, h,
                  (unsigned) kLibMaxFrames, (unsigned) kLibRulesPlayed);
}

// One picture in the list, after a comma unless it is the first. kind is
// its kind's name (pic_kind_name). The name needs no escaping
// (lib_set_name).
inline int lib_item_json(char *buf, size_t size, const LibItem &it, const char *kind, bool first) {
  return snprintf(buf, size,
                  "%s{\"id\":%u,\"n\":\"%s\",\"k\":\"%s\",\"w\":%u,\"h\":%u,\"f\":%u,\"b\":%u,\"ms\":%u,\"r\":%u}",
                  first ? "" : ",", (unsigned) it.id, it.name, kind, it.w, it.h, it.frames, (unsigned) it.bytes,
                  (unsigned) it.loop_ms, it.rules);
}

}  // namespace espn
