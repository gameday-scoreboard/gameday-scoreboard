// Shared storage (components/storage_area): the folder names features may use,
// the checks that keep a failed mount from formatting an area with files in
// it (or one it couldn't read), a Factory Reset that empties it whatever
// the power does, and the Waveshare flash map that holds the area
// (firmware/partitions-waveshare.csv).
//
// The map's expected offsets are the table read back from a Waveshare panel
// on the new map (12/14) and, for otadata, phy_init and nvs, from today's
// release map: nvs has to stay exactly where every earlier build put it, or
// an owner's settings are lost on the move.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "flash_move.h"
#include "storage_path.h"

using namespace esphome::storage_area;

static int checks = 0, failures = 0;

static void check(bool ok, const std::string &what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what.c_str());
  }
}

static void names() {
  const char *good[] = {"media", "logos", "backups", "a", "logo_cache", "x-2", "0", "abcdefghijklmnopqrstuvwx"};
  for (const char *n : good)
    check(feature_name_ok(n), std::string("good name refused: ") + n);
  const char *bad[] = {"",       "..",     ".",      "a/b",        "/media", "Media",    "media ", "-x",
                       "a.b",    "me\\dia", "\xc3\xa9", "abcdefghijklmnopqrstuvwxy" /* 25 */};
  for (const char *n : bad)
    check(!feature_name_ok(n), std::string("bad name taken: ") + n);
  check(!feature_name_ok(nullptr), "null name taken");
}

static void paths() {
  char out[32];
  check(folder_path("/storage", "media", out, sizeof(out)) && std::strcmp(out, "/storage/media") == 0,
        "media's folder is /storage/media");
  // "/storage/media" is 14 characters: 15 bytes fit it, 14 don't.
  char exact[15];
  check(folder_path("/storage", "media", exact, sizeof(exact)) && std::strcmp(exact, "/storage/media") == 0,
        "a buffer of exactly 15 bytes fits /storage/media");
  char short_[14];
  std::memset(short_, 'x', sizeof(short_));
  check(!folder_path("/storage", "media", short_, sizeof(short_)) && short_[0] == '\0',
        "a 14-byte buffer is refused and left empty");
  std::memset(out, 'x', sizeof(out));
  check(!folder_path("/storage", "../nvs", out, sizeof(out)) && out[0] == '\0', "a climbing name leaves out empty");
  check(!folder_path(nullptr, "media", out, sizeof(out)) && out[0] == '\0', "no root");
  check(!folder_path("/storage", "media", nullptr, 10), "no buffer");
  check(!folder_path("/storage", "media", out, 0), "a zero-length buffer");
  // The longest name allowed fits the buffer size the header suggests.
  char longest[sizeof("/storage/") + kMaxFeatureName];
  check(folder_path("/storage", "abcdefghijklmnopqrstuvwx", longest, sizeof(longest)),
        "the longest name fits /storage/ plus kMaxFeatureName plus the terminator");
}

// LittleFS's SPEC.md: a superblock block starts with a 32-bit revision
// count, then the name tag, then the 8 bytes "littlefs", always at offset 8.
static void magic() {
  unsigned char block[32];
  std::memset(block, 0xff, sizeof(block));  // erased flash
  check(!has_littlefs_magic(block, sizeof(block)), "an erased block is blank");
  const unsigned char rev_and_tag[8] = {0x03, 0x00, 0x00, 0x00, 0xf0, 0x0f, 0xff, 0xf7};
  std::memcpy(block, rev_and_tag, 8);
  std::memcpy(block + 8, "littlefs", 8);
  check(has_littlefs_magic(block, sizeof(block)), "a superblock is a file system");
  check(has_littlefs_magic(block, 16), "16 bytes are enough to tell");
  check(!has_littlefs_magic(block, 15), "15 bytes aren't");
  check(!has_littlefs_magic(nullptr, 16), "no bytes");
  block[15] = 'X';
  check(!has_littlefs_magic(block, sizeof(block)), "\"littlefX\" isn't the name");
  // The name anywhere but offset 8 (an old app's bytes that happen to hold it).
  unsigned char shifted[32];
  std::memset(shifted, 0, sizeof(shifted));
  std::memcpy(shifted + 4, "littlefs", 8);
  check(!has_littlefs_magic(shifted, sizeof(shifted)), "the name at offset 4 doesn't count");
  std::memset(shifted, 0, sizeof(shifted));
  std::memcpy(shifted + 9, "littlefs", 8);
  check(!has_littlefs_magic(shifted, sizeof(shifted)), "the name at offset 9 doesn't count");
}

// What a failed mount may do with the area (storage_path.h read_area and
// format_after_failed_mount). The cases come from the card's two gaps: a
// read that fails must never count as blank, and an area that holds a
// superblock's name but has never mounted on this panel (a first format cut
// off by a power loss) must be formatted, not left absent for good.
static void format_decision() {
  unsigned char erased[16], superblock[16], app[16];
  std::memset(erased, 0xff, sizeof(erased));  // erased flash
  std::memset(superblock, 0xff, sizeof(superblock));
  const unsigned char rev_and_tag[8] = {0x03, 0x00, 0x00, 0x00, 0xf0, 0x0f, 0xff, 0xf7};
  std::memcpy(superblock, rev_and_tag, 8);
  std::memcpy(superblock + 8, "littlefs", 8);
  // The start of an ESP32 app image (magic 0xE9) left from an old app slot.
  const unsigned char app_head[16] = {0xe9, 0x06, 0x02, 0x4f, 0x10, 0x12, 0x38, 0x40,
                                      0xee, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00};
  std::memcpy(app, app_head, sizeof(app));

  // Reading the start of the area.
  check(read_area(erased, erased, 16) == AreaRead::BLANK, "two erased blocks read blank");
  check(read_area(app, erased, 16) == AreaRead::BLANK, "an old app's bytes read blank");
  check(read_area(superblock, erased, 16) == AreaRead::FILE_SYSTEM, "a superblock in block 0");
  check(read_area(erased, superblock, 16) == AreaRead::FILE_SYSTEM, "a superblock in block 1");
  check(read_area(nullptr, nullptr, 16) == AreaRead::UNREADABLE, "both reads failed: unreadable, not blank");
  check(read_area(nullptr, erased, 16) == AreaRead::UNREADABLE, "block 0 failed, block 1 blank: unreadable");
  check(read_area(erased, nullptr, 16) == AreaRead::UNREADABLE, "block 1 failed, block 0 blank: unreadable");
  check(read_area(nullptr, superblock, 16) == AreaRead::FILE_SYSTEM,
        "block 0 failed but block 1 holds a superblock: a file system");
  check(read_area(superblock, nullptr, 16) == AreaRead::FILE_SYSTEM,
        "block 1 failed but block 0 holds a superblock: a file system");
  check(read_area(erased, erased, 15) == AreaRead::UNREADABLE, "15 bytes can't show it's blank");

  const MountedBefore all[] = {MountedBefore::NO, MountedBefore::YES, MountedBefore::UNKNOWN, MountedBefore::NO_NOTE};
  for (MountedBefore m : all) {
    const std::string when = m == MountedBefore::NO        ? " (note: not mounted since)"
                             : m == MountedBefore::YES     ? " (note: mounted before)"
                             : m == MountedBefore::NO_NOTE ? " (no note)"
                                                           : " (NVS unknown)";
    // Gap 1: both reads failed, so nothing says the area is blank. Never format.
    check(!format_after_failed_mount(read_area(nullptr, nullptr, 16), m), "both reads failed formats" + when);
    check(!format_after_failed_mount(read_area(nullptr, erased, 16), m), "block 0's read failed formats" + when);
    check(!format_after_failed_mount(read_area(erased, nullptr, 16), m), "block 1's read failed formats" + when);
    // A blank area always formats: a new unit or a panel moved to this map.
    check(format_after_failed_mount(read_area(erased, erased, 16), m), "a blank area isn't formatted" + when);
    check(format_after_failed_mount(read_area(app, erased, 16), m), "an old app slot isn't formatted" + when);
  }
  // Gap 2: a superblock's name with no file system behind it.
  check(format_after_failed_mount(AreaRead::FILE_SYSTEM, MountedBefore::NO),
        "an area that never mounted here (cut-off first format) isn't formatted");
  check(!format_after_failed_mount(AreaRead::FILE_SYSTEM, MountedBefore::YES),
        "an area that mounted before (owner files may be in it) is formatted");
  check(!format_after_failed_mount(AreaRead::FILE_SYSTEM, MountedBefore::UNKNOWN),
        "an area is formatted when NVS couldn't say whether it mounted");
  check(!format_after_failed_mount(AreaRead::FILE_SYSTEM, MountedBefore::NO_NOTE),
        "an area with no note (NVS erased) is formatted");

  // Reading the note (mounted_from_note). The byte's meaning is fixed by
  // storage.cpp: 0 is written before a format starts, 1 after a mount.
  check(mounted_from_note(NoteRead::FOUND, 0) == MountedBefore::NO, "a note of 0 should say not mounted since");
  check(mounted_from_note(NoteRead::FOUND, 1) == MountedBefore::YES, "a note of 1 should say mounted before");
  check(mounted_from_note(NoteRead::FOUND, 2) == MountedBefore::ERASE, "a note of 2 should say erase");
  check(mounted_from_note(NoteRead::FOUND, 3) == MountedBefore::YES, "an unknown note never lets a format through");
  check(mounted_from_note(NoteRead::MISSING, 0) == MountedBefore::NO_NOTE, "a missing note should say no note");
  check(mounted_from_note(NoteRead::FAILED, 0) == MountedBefore::UNKNOWN, "a failed NVS read should say unknown");

  // ESPHome erases all of NVS at a boot that finds it damaged, before any
  // setup() runs. If the area also fails to mount on that start, its files
  // must stay: the missing note isn't proof it never held any.
  check(!format_after_failed_mount(read_area(superblock, erased, 16), mounted_from_note(NoteRead::MISSING, 0)),
        "a file system is formatted after NVS was erased");
  // A first format cut off by a power loss (the note of 0 went down before
  // it) still formats again.
  check(format_after_failed_mount(read_area(superblock, erased, 16), mounted_from_note(NoteRead::FOUND, 0)),
        "a cut-off first format should format again");
  // An area that mounted before.
  check(!format_after_failed_mount(read_area(erased, superblock, 16), mounted_from_note(NoteRead::FOUND, 1)),
        "an area that has mounted is formatted");

  // After a mount, the note says 1 again (note_after_mount). A format writes
  // 0 first, so a blank area formatted on a panel whose note was 1 must
  // write 1 again, or a failed mount at the next start would format the
  // files kept since (seen on a panel: the note stayed 0 until a restart).
  check(note_after_mount(MountedBefore::YES, true), "a format over a note of 1 should write 1 again");
  check(!note_after_mount(MountedBefore::YES, false), "a plain mount with a note of 1 writes again");
  check(note_after_mount(MountedBefore::NO, true), "a format over a note of 0 should write 1");
  check(note_after_mount(MountedBefore::NO, false), "a mount with a note of 0 should write 1");
  check(note_after_mount(MountedBefore::NO_NOTE, false), "a mount with no note should write 1");
  check(note_after_mount(MountedBefore::UNKNOWN, false), "a mount when NVS couldn't say should write 1");
}

// A panel's flash, as far as a Factory Reset goes, and the power running out
// after a set number of writes to it. The rules here are LittleFS's and
// ESP-IDF's, not storage.cpp's: the area mounts from either superblock, a
// mount with neither fails, and an erase of NVS takes the note with it.
struct PowerCut {};

struct Panel {
  bool super[2] = {true, true};  // a superblock in blocks 0 and 1
  bool pictures = true;          // the old owner's files, behind the superblocks
  bool settings = true;
  int note = kNoteMounted;  // -1: none
  bool present = false;     // the last start mounted the area

  int writes_left = -1;       // -1: the power stays on
  bool area_erases = true;    // the flash chip takes an erase of the area
  int refused = 0;            // erases it refuses before it takes one
  bool cut_with_settings = false;  // the power goes right after the settings do
  bool note_saves = true;     // NVS takes a write
  bool mount_fails = false;   // the next mount fails whatever is there

  void write() {
    if (writes_left == 0)
      throw PowerCut{};
    if (writes_left > 0)
      writes_left--;
  }
  bool save_note(int value) {
    if (!note_saves)
      return false;
    write();
    note = value;
    return true;
  }
  bool erase_start() {
    if (refused > 0) {
      refused--;
      return false;
    }
    for (bool &s : super) {
      if (!area_erases)
        return false;
      write();
      s = false;
    }
    return true;
  }

  // PanelLayout::factory_reset()'s steps, in its order.
  void reset() {
    erase_for_reset([this](int v) { return save_note(v); }, [this]() { return erase_start(); });
    write();
    settings = false;
    note = -1;
    if (cut_with_settings)
      throw PowerCut{};
    save_note(kNoteErase);
  }

  // StorageComponent::setup()'s steps, in its order.
  void start() {
    present = false;
    MountedBefore before =
        note < 0 ? mounted_from_note(NoteRead::MISSING, 0) : mounted_from_note(NoteRead::FOUND, (unsigned char) note);
    if (!finish_reset(before, [this](int v) { return save_note(v); }, [this]() { return erase_start(); }))
      return;
    const bool file_system = super[0] || super[1];
    bool formatted = false;
    if (!file_system || mount_fails) {
      mount_fails = false;
      if (!format_after_failed_mount(file_system ? AreaRead::FILE_SYSTEM : AreaRead::BLANK, before))
        return;
      if (before != MountedBefore::NO)
        save_note(kNoteMayFormat);
      write();
      super[0] = super[1] = true;
      pictures = false;
      formatted = true;
    }
    if (note_after_mount(before, formatted))
      save_note(kNoteMounted);
    present = true;
  }

  bool shows_pictures() const { return present && pictures; }
};

// Runs a reset and the start after it with the power cut after n writes, then
// starts again with the power on. False once n is past the last write.
static bool reset_cut_after(Panel &p, int n) {
  p.writes_left = n;
  bool cut = false;
  try {
    p.reset();
    p.start();
  } catch (const PowerCut &) {
    cut = true;
  }
  p.writes_left = -1;
  if (cut)
    p.start();
  return cut;
}

static void factory_reset() {
  // The whole reset: empty, usable, and still so at the starts after it.
  Panel p;
  p.reset();
  p.start();
  check(p.present && !p.pictures && !p.settings, "a reset should leave an empty area that works");
  check(p.note == kNoteMounted, "the start after a reset should note the mount");
  p.pictures = true;  // the new owner adds one
  p.start();
  check(p.shows_pictures(), "a restart after the reset should keep the new owner's pictures");
  p.mount_fails = true;
  p.start();
  check(!p.present && p.pictures, "a failed mount after the reset should leave the new owner's pictures");
  p.start();
  check(p.shows_pictures(), "and they should be back at the next start that mounts");

  // A power cut after every write of the reset and of the start after it.
  int n = 0;
  for (;; n++) {
    Panel c;
    const bool cut = reset_cut_after(c, n);
    const std::string at = " (power cut after write " + std::to_string(n) + ")";
    check(c.settings || !c.shows_pictures(), "pictures back on a panel whose settings were erased" + at);
    // Once the reset has begun, no start mounts an area that lost one of its
    // two superblocks: the files behind the other may be out of date.
    check(n == 0 || !c.pictures, "a reset that began should empty the area" + at);
    check(c.present, "the area should work after a cut-off reset" + at);
    c.pictures = true;
    c.start();
    check(c.shows_pictures(), "pictures added after a cut-off reset should stay" + at);
    if (!cut)
      break;
  }
  // The note, two superblocks, NVS and the note again, then the start's two
  // superblocks, note, format and note.
  check(n == 10, "the cuts should cover all 10 writes, not " + std::to_string(n));
  // With nothing written yet, nothing was reset.
  Panel none;
  reset_cut_after(none, 0);
  check(none.settings && none.shows_pictures(), "a cut before the first write should change nothing");

  // An area that wouldn't mount when the reset ran, and would at the start
  // after it: its files must not come back.
  Panel hidden;
  hidden.mount_fails = true;
  hidden.start();
  check(!hidden.present && hidden.pictures, "a failed mount with no reset should leave the files");
  hidden.reset();
  hidden.start();
  check(hidden.present && !hidden.pictures, "a reset of an area that wouldn't mount should empty it");

  // Flash that won't erase: the area stays hidden, and a later start that
  // can erase it does.
  Panel stuck;
  stuck.area_erases = false;
  stuck.reset();
  stuck.start();
  check(!stuck.settings && !stuck.present, "an area that won't erase should stay hidden after the reset");
  stuck.start();
  check(!stuck.present, "and at the next start");
  stuck.area_erases = true;
  stuck.start();
  check(stuck.present && !stuck.pictures, "and be emptied at the first start that can");

  // One refused erase is tried again before the settings go, so a power cut
  // right after them still finds a blank area.
  Panel once;
  once.refused = 1;
  once.cut_with_settings = true;
  check(reset_cut_after(once, -1), "the power should go with the settings");
  check(!once.settings && once.present && !once.pictures, "a refused erase should be tried again before the settings go");

  // A note that can't be changed from 2: no pictures may go in, since the
  // next start would erase them.
  Panel full;
  full.reset();
  full.note_saves = false;
  full.start();
  check(!full.present, "an area whose note still says erase should stay hidden");
  // A note that couldn't be written at all: the superblocks went anyway.
  Panel unsaved;
  unsaved.note_saves = false;
  unsaved.reset();
  unsaved.start();
  check(unsaved.present && !unsaved.pictures, "a reset that couldn't write its note should still empty the area");

  // Without a reset nothing is erased: a start leaves every note but 2 alone.
  const MountedBefore others[] = {MountedBefore::NO, MountedBefore::YES, MountedBefore::UNKNOWN,
                                  MountedBefore::NO_NOTE};
  for (MountedBefore m : others) {
    MountedBefore note = m;
    int calls = 0;
    check(finish_reset(note, [&calls](int) { return ++calls > 0; }, [&calls]() { return ++calls > 0; }) &&
              calls == 0 && note == m,
          "a start with no reset behind it should erase and write nothing");
  }
}

struct Row {
  std::string name, type, subtype;
  unsigned long offset, size;
};

static std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r");
  const size_t b = s.find_last_not_of(" \t\r");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static std::vector<Row> read_map(const char *path) {
  std::vector<Row> rows;
  std::ifstream in(path);
  std::string line;
  while (std::getline(in, line)) {
    line = trim(line);
    if (line.empty() || line[0] == '#')
      continue;
    std::stringstream ss(line);
    std::string f[5];
    for (auto &x : f) {
      std::getline(ss, x, ',');
      x = trim(x);
    }
    rows.push_back({f[0], f[1], f[2], std::strtoul(f[3].c_str(), nullptr, 0), std::strtoul(f[4].c_str(), nullptr, 0)});
  }
  return rows;
}

static const Row *find(const std::vector<Row> &rows, const char *name) {
  for (const auto &r : rows)
    if (r.name == name)
      return &r;
  return nullptr;
}

static void expect(const std::vector<Row> &rows, const char *name, const char *type, const char *subtype,
                   unsigned long offset, unsigned long size) {
  const Row *r = find(rows, name);
  char what[160];
  std::snprintf(what, sizeof(what), "%s is %s/%s at 0x%lx, 0x%lx bytes", name, type, subtype, offset, size);
  check(r != nullptr && r->type == type && r->subtype == subtype && r->offset == offset && r->size == size, what);
}

static void waveshare_map() {
  const auto rows = read_map("../firmware/partitions-waveshare.csv");
  check(rows.size() == 6, "the Waveshare map has six partitions");
  // Where today's map has them (ESPHome's default 32 MB table).
  expect(rows, "otadata", "data", "ota", 0x9000, 0x2000);
  expect(rows, "phy_init", "data", "phy", 0xb000, 0x1000);
  expect(rows, "nvs", "data", "nvs", 0x1f90000, 448 * 1024);
  // The new part: 10 MB slots and the storage area between app1 and nvs.
  expect(rows, "app0", "app", "ota_0", 0x10000, 10 * 1024 * 1024);
  expect(rows, "app1", "app", "ota_1", 0xa10000, 10 * 1024 * 1024);
  expect(rows, "storage", "data", "littlefs", 0x1410000, 0xb80000);
  // One LittleFS area: the component mounts the first one it finds.
  int littlefs = 0;
  for (const auto &r : rows)
    littlefs += r.subtype == "littlefs";
  check(littlefs == 1, "exactly one littlefs partition");
  // No gaps or overlaps from the first app to the end of the 32 MB chip, and
  // app slots on 64 KB boundaries (ESP-IDF refuses others).
  unsigned long at = 0x10000;
  for (const char *n : {"app0", "app1", "storage", "nvs"}) {
    const Row *r = find(rows, n);
    if (r == nullptr)
      continue;
    check(r->offset == at, std::string(n) + " starts where the one before it ends");
    at = r->offset + r->size;
  }
  check(at == 32ul * 1024 * 1024, "the map ends at 32 MB");
  for (const char *n : {"app0", "app1"}) {
    const Row *r = find(rows, n);
    check(r != nullptr && r->offset % 0x10000 == 0, std::string(n) + " on a 64 KB boundary");
  }
}

// esp_littlefs_partition_info's used figure, the way esp_littlefs.c works
// it out: MIN(total, block_size * lfs_fs_size()) in 32-bit unsigned
// arithmetic, with lfs_fs_size's int32 result (an error is negative).
static size_t littlefs_used(uint32_t total, uint32_t block_size, int32_t fs_size) {
  const uint32_t used = block_size * (uint32_t) fs_size;
  return used < total ? used : total;
}

static void space_figures() {
  const uint32_t total = 0xB80000;  // the Waveshare area, 2,944 blocks of 4 KB
  check(space_read(total, littlefs_used(total, 4096, 2)), "a new area's two blocks read");
  check(space_read(total, littlefs_used(total, 4096, 2943)), "an area one block short of full reads");
  // LFS_ERR_CORRUPT (-84) and LFS_ERR_IO (-5) from the walk wrap to more
  // than the area and come back as a full area: not read.
  check(littlefs_used(total, 4096, -84) == total, "a failed walk comes back as a full area");
  check(!space_read(total, littlefs_used(total, 4096, -84)), "a corrupt walk doesn't read as full");
  check(!space_read(total, littlefs_used(total, 4096, -5)), "a walk's read error doesn't read as full");
  check(!space_read(0, 0), "an area of 0 bytes doesn't read");
}

// ---- the move from the older map (flash_move.h) ----

using Table = std::vector<uint8_t>;

static void put(Table &t, size_t i, uint8_t type, uint8_t subtype, uint32_t offset, uint32_t size) {
  uint8_t *e = t.data() + i * kTableEntry;
  std::memset(e, 0, kTableEntry);
  e[0] = 0xAA;
  e[1] = 0x50;
  e[2] = type;
  e[3] = subtype;
  for (int b = 0; b < 4; b++) {
    e[4 + b] = offset >> (8 * b);
    e[8 + b] = size >> (8 * b);
  }
}

// ESPHome's default 32 MB map, read back from a 2026.11 Waveshare build.
static Table old_table() {
  Table t(kTableBytes, 0xFF);
  put(t, 0, 1, 0x00, 0x9000, 0x2000);
  put(t, 1, 1, 0x01, 0xB000, 0x1000);
  put(t, 2, 0, 0x10, 0x10000, 0xFC0000);
  put(t, 3, 0, 0x11, 0xFD0000, 0xFC0000);
  put(t, 4, 1, 0x02, 0x1F90000, 0x70000);
  return t;
}

static Table new_table() {
  Table t(kTableBytes, 0xFF);
  size_t i = 0;
  for (const auto &r : read_map("../firmware/partitions-waveshare.csv")) {
    const uint8_t type = r.type == "app" ? 0 : 1;
    const uint8_t sub = r.subtype == "ota_0"      ? 0x10
                        : r.subtype == "ota_1"    ? 0x11
                        : r.subtype == "phy"      ? 0x01
                        : r.subtype == "nvs"      ? 0x02
                        : r.subtype == "littlefs" ? 0x83
                                                  : 0x00;
    put(t, i++, type, sub, r.offset, r.size);
  }
  return t;
}

static void move_plan() {
  const uint32_t flash = 32u * 1024 * 1024, len = 6u * 1024 * 1024;
  const Table now = old_table(), to = new_table();
  auto plan = [&](const Table &a, const Table &b, uint32_t at, uint32_t n, uint32_t chip) {
    return plan_move(a.data(), b.data(), at, n, chip);
  };
  check(plan(now, to, 0x10000, len, flash) == MovePlan::WRITE, "from the first slot: write the table");
  check(plan(now, to, 0xFD0000, len, flash) == MovePlan::COPY, "from the second slot: copy first");
  check(plan(now, to, 0x10000, 0xA00000, flash) == MovePlan::WRITE, "firmware that just fits a 10 MB slot");
  check(plan(now, to, 0x10000, 0xA00001, flash) == MovePlan::REFUSED, "firmware a byte over a 10 MB slot");
  check(plan(now, to, 0x10000, 0, flash) == MovePlan::REFUSED, "a firmware length that didn't read");
  check(plan(now, to, 0x810000, 0x900000, flash) == MovePlan::REFUSED, "a copy over the running firmware");
  check(plan(now, to, 0x10000, len, 16u * 1024 * 1024) == MovePlan::REFUSED, "a 16 MB chip");
  check(plan(Table(kTableBytes, 0xFF), to, 0x10000, len, flash) == MovePlan::REFUSED, "no table in flash");
  check(plan(now, Table(kTableBytes, 0xFF), 0x10000, len, flash) == MovePlan::REFUSED, "no table in the build");
  // Settings, the slot choice or the radio calibration somewhere else.
  Table t = now;
  put(t, 4, 1, 0x02, 0x1F80000, 0x70000);
  check(plan(t, to, 0x10000, len, flash) == MovePlan::REFUSED, "settings at another place");
  t = now;
  put(t, 4, 1, 0x02, 0x1F90000, 0x60000);
  check(plan(t, to, 0x10000, len, flash) == MovePlan::REFUSED, "settings of another size");
  t = now;
  put(t, 0, 1, 0x00, 0xA000, 0x2000);
  check(plan(t, to, 0x10000, len, flash) == MovePlan::REFUSED, "otadata at another place");
  t = now;
  put(t, 2, 0, 0x10, 0x20000, 0xFB0000);
  check(plan(t, to, 0x20000, len, flash) == MovePlan::REFUSED, "a first slot at another place");
  // A partition of the builder's own, in the room two smaller slots leave
  // before the settings.
  Table small = now;
  put(small, 2, 0, 0x10, 0x10000, 0xA00000);
  put(small, 3, 0, 0x11, 0xA10000, 0xA00000);
  check(plan(small, to, 0x10000, len, flash) == MovePlan::WRITE, "smaller slots with nothing else in the map");
  t = small;
  put(t, 5, 1, 0x82, 0x1410000, 0x100000);
  check(plan(t, to, 0x10000, len, flash) == MovePlan::REFUSED, "a file system the move doesn't know");
  t = small;
  put(t, 5, 1, 0x02, 0x1410000, 0x10000);
  check(plan(t, to, 0x10000, len, flash) == MovePlan::REFUSED, "a second partition of settings");
  t = small;
  put(t, 5, 0, 0x12, 0x1410000, 0x100000);
  check(plan(t, to, 0x10000, len, flash) == MovePlan::REFUSED, "a third firmware slot");
  t = small;
  put(t, 5, 0x40, 0x00, 0x1410000, 0x10000);
  check(plan(t, to, 0x10000, len, flash) == MovePlan::REFUSED, "a type of partition the builder made up");
  // Whether this start is known to be good.
  check(!start_good(true, true, 10 * kGoodStartMs), "still to be marked good, however long it has run");
  check(start_good(true, false, 0), "marked good, or it needs no mark");
  check(!start_good(false, false, 30 * 1000), "no answer in the first minute: not yet");
  check(!start_good(false, false, kGoodStartMs - 1), "no answer: not before three minutes");
  check(start_good(false, false, kGoodStartMs), "no answer, and it ran for three minutes");
  // Six entries; the rest is 0xFF, which an erase leaves.
  check(table_used(to.data()) == 6 * kTableEntry, "the bytes a table uses");
  check(table_used(Table(kTableBytes, 0xFF).data()) == 0, "an erased table uses none");
  // A write that stopped partway leaves a table with no MD5 entry, or none.
  auto md5 = [](Table t) {
    const size_t used = table_used(t.data());
    std::memset(t.data() + used, 0xEB, 2);
    std::memset(t.data() + used + 16, 0x11, 16);
    return t;
  };
  check(table_has_md5(md5(now).data()), "the whole older table");
  check(table_has_md5(md5(to).data()), "the whole new table");
  check(!table_has_md5(Table(kTableBytes, 0xFF).data()), "an erased table isn't whole");
  check(!table_has_md5(now.data()), "entries with no MD5 aren't whole");
  for (size_t n = 1; n <= 6; n++) {
    Table part = md5(to);
    std::fill(part.begin() + n * kTableEntry, part.end(), 0xFF);
    check(!table_has_md5(part.data()), "a write that stopped after " + std::to_string(n) + " entries");
  }
  Table full(kTableBytes, 0xFF);
  for (size_t i = 0; i < kTableBytes / kTableEntry; i++)
    put(full, i, 1, 0x40, 0x10000, 0x1000);
  check(!table_has_md5(full.data()), "entries to the end leave no room for the MD5");
  // The count of tries is this build's own.
  const uint32_t build = 0xABCDEF12;
  check(move_tries(0, build) == 0, "no note: no tries yet");
  for (uint8_t n : {uint8_t{1}, kMoveTries})
    check(move_tries(move_note(build, n), build) == n, "a build reads its own tries");
  check(move_tries(move_note(build, kMoveTries), build + 1) == 0, "another build starts over");
  check(move_limit(MovePlan::COPY) == kMoveTries, "a copy gets all the tries but the table's own");
  check(kMoveTries < move_limit(MovePlan::WRITE), "a copy on the last try leaves one for the table");
  // What a move that stopped tells the owner: a restart tries again, or only
  // the next update does. Six tries, and a seventh for the table alone.
  check(move_may_try(0, build, MovePlan::COPY), "a panel that hasn't tried may");
  check(move_may_try(move_note(build, 5), build, MovePlan::COPY), "a copy that failed five times gets a sixth");
  check(!move_may_try(move_note(build, 6), build, MovePlan::COPY), "a copy that failed six times waits for an update");
  check(move_may_try(move_note(build, 6), build, MovePlan::WRITE), "the table gets a seventh");
  check(!move_may_try(move_note(build, 7), build, MovePlan::WRITE), "and no eighth");
  check(move_may_try(move_note(build, 7), build + 1, MovePlan::WRITE), "the next update starts over");
  // A start that couldn't read the map tells the two apart by its own slot.
  check(plan_by_slot(to.data(), 0x10000) == MovePlan::WRITE, "map not read, in the first slot: the table is next");
  check(plan_by_slot(to.data(), 0xFD0000) == MovePlan::COPY, "map not read, in the second slot: the copy is next");
  check(plan_by_slot(Table(kTableBytes, 0xFF).data(), 0x10000) == MovePlan::REFUSED, "no first slot in the build's map");
}

int main() {
  move_plan();
  names();
  paths();
  magic();
  format_decision();
  factory_reset();
  waveshare_map();
  space_figures();
  std::printf("test_storage: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
