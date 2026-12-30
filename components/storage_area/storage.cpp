// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "storage.h"
#include "storage_component.h"
#include "storage_path.h"

#include <atomic>
#include <cerrno>
#include <cinttypes>
#include <cstring>
#include <sys/stat.h>

#include <esp_littlefs.h>
#include <esp_partition.h>
#include <nvs.h>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::storage_area {

static const char *const TAG = "storage";
static const char *const ROOT = "/storage";

// Shared data: setup() on the main loop writes g_partition, then sets
// g_present (release). Any task may read both after seeing g_present true
// (acquire); nothing writes them again.
static const esp_partition_t *g_partition = nullptr;
static std::atomic<bool> g_present{false};
// What setup() found, for dump_config (main loop only).
static const char *g_why_absent = "not set up";
static bool g_formatted = false;
// Why it was formatted, for the format warning: blank, emptied by a Factory
// Reset, or the note says it hasn't mounted.
static const char *g_format_why = "";
static uint32_t g_mount_ms = 0;

bool present() { return g_present.load(std::memory_order_acquire); }

const char *root() { return ROOT; }

bool folder(const char *feature, char *out, size_t n) {
  if (!folder_path(ROOT, feature, out, n))
    return false;
  if (!present()) {
    out[0] = '\0';
    return false;
  }
  if (::mkdir(out, 0775) == 0)
    return true;
  const int err = errno;
  struct stat st {};
  if (err == EEXIST && ::stat(out, &st) == 0 && S_ISDIR(st.st_mode))
    return true;
  ESP_LOGW(TAG, "Couldn't make %s (errno %d)", out, err);
  out[0] = '\0';
  return false;
}

bool space(size_t &total_bytes, size_t &used_bytes) {
  total_bytes = used_bytes = 0;
  if (!present())
    return false;
  if (esp_littlefs_partition_info(g_partition, &total_bytes, &used_bytes) == ESP_OK &&
      space_read(total_bytes, used_bytes))
    return true;
  total_bytes = used_bytes = 0;
  return false;
}

size_t used() {
  size_t t, u;
  return space(t, u) ? u : 0;
}

size_t total() {
  size_t t, u;
  return space(t, u) ? t : 0;
}

// Reads the start of blocks 0 and 1 for a superblock's name
// (storage_path.h read_area). A block whose read fails counts as unknown,
// never as blank.
static AreaRead read_start(const esp_partition_t *part) {
  static constexpr size_t BLOCK = 4096;  // LittleFS's block here: one flash sector
  unsigned char b0[16], b1[16];
  const bool ok0 = esp_partition_read(part, 0, b0, sizeof(b0)) == ESP_OK;
  const bool ok1 = esp_partition_read(part, BLOCK, b1, sizeof(b1)) == ESP_OK;
  return read_area(ok0 ? b0 : nullptr, ok1 ? b1 : nullptr, sizeof(b0));
}

// Erases blocks 0 and 1, where LittleFS keeps its superblocks: without them
// nothing in the area can be found. True when both read blank after.
static bool erase_start(const esp_partition_t *part) {
  static constexpr size_t SUPERBLOCKS = 2 * 4096;
  const esp_err_t err = esp_partition_erase_range(part, 0, SUPERBLOCKS);
  if (err != ESP_OK)
    ESP_LOGE(TAG, "Couldn't erase the start of the storage area: %s", esp_err_to_name(err));
  return err == ESP_OK && read_start(part) == AreaRead::BLANK;
}

// The area, found by its data subtype, not its label: the map names it
// "storage", and test panels moved by an earlier build named the same area
// "media". There is at most one LittleFS area in any of this firmware's maps.
static const esp_partition_t *find_area() {
  return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_LITTLEFS, nullptr);
}

// The note on the area (storage_path.h MountedBefore): one byte in an NVS
// namespace of its own. 0, written before a format starts: the area hasn't
// mounted since, so a failed mount may format it again. 1, written after a
// mount: owner files may be in it. 2, written by Factory Reset: the next
// start empties it. No byte: NVS was erased, so nothing says a format is
// safe. Keep the names: a later build that reads another key would format an
// area this one filled.
static const char *const MOUNTED_NAMESPACE = "storage";
static const char *const MOUNTED_KEY = "mounted";

static MountedBefore load_mounted() {
  nvs_handle_t h;
  esp_err_t err = nvs_open(MOUNTED_NAMESPACE, NVS_READONLY, &h);
  if (err == ESP_ERR_NVS_NOT_FOUND)  // the namespace isn't there: NVS was erased or never written
    return mounted_from_note(NoteRead::MISSING, 0);
  if (err != ESP_OK)
    return mounted_from_note(NoteRead::FAILED, 0);
  uint8_t value = 0;
  err = nvs_get_u8(h, MOUNTED_KEY, &value);
  nvs_close(h);
  if (err == ESP_ERR_NVS_NOT_FOUND)
    return mounted_from_note(NoteRead::MISSING, 0);
  return mounted_from_note(err == ESP_OK ? NoteRead::FOUND : NoteRead::FAILED, value);
}

// Writes the note, one of storage_path.h's kNote values.
static bool save_mounted(uint8_t value) {
  nvs_handle_t h;
  if (nvs_open(MOUNTED_NAMESPACE, NVS_READWRITE, &h) != ESP_OK)
    return false;
  const bool ok = nvs_set_u8(h, MOUNTED_KEY, value) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

bool erase_for_reset() {
  const esp_partition_t *part = find_area();
  if (part == nullptr)
    return true;
  const bool erased = erase_for_reset(
      [](uint8_t note) {
        const bool saved = save_mounted(note);
        if (!saved)
          ESP_LOGW(TAG, "Factory reset: couldn't note that the storage area is being erased");
        return saved;
      },
      [part]() { return erase_start(part); });
  if (erased)
    ESP_LOGI(TAG, "Factory reset: erased the storage area and its files");
  else
    ESP_LOGE(TAG, "Factory reset: the storage area didn't erase; the next start tries again");
  return erased;
}

void note_after_reset() {
  if (find_area() != nullptr && !save_mounted(kNoteErase))
    ESP_LOGW(TAG, "Factory reset: couldn't note that the next start should empty the storage area");
}

static esp_err_t mount(const esp_partition_t *part, bool format) {
  esp_vfs_littlefs_conf_t conf = {};
  conf.base_path = ROOT;
  conf.partition = part;
  conf.format_if_mount_failed = format;
  return esp_vfs_littlefs_register(&conf);
}

void StorageComponent::setup() {
  const esp_partition_t *part = find_area();
  if (part == nullptr) {
    g_why_absent = "no storage area in this panel's flash map";
    ESP_LOGI(TAG, "No storage area in this panel's flash map; features that keep files stay hidden");
    this->move_setup_();
    return;
  }
  MountedBefore before = load_mounted();
  const bool after_reset = before == MountedBefore::ERASE;
  const uint32_t start = millis();
  if (!finish_reset(before, save_mounted, [part]() { return erase_start(part); })) {
    g_why_absent = "a Factory Reset couldn't finish erasing the storage area";
    ESP_LOGE(TAG, "Couldn't finish the Factory Reset's erase of the storage area; features that keep files stay "
                  "hidden, and the next start tries again");
    return;
  }
  esp_err_t err = mount(part, false);
  if (err == ESP_FAIL) {
    const AreaRead area = read_start(part);
    if (format_after_failed_mount(area, before)) {
      // A blank area (a new unit after the factory flash erased the chip,
      // one holding an old app slot's bytes on a panel moved to this map, or
      // one a Factory Reset emptied) or one whose note says it hasn't mounted
      // since (a first format cut off by a power loss) has nothing to lose.
      // The note goes down first, so a power cut during this format leaves
      // one that lets the next start format again. A note that can't be
      // written doesn't stop the format: the area has nothing to lose now,
      // and a cut-off format then waits for a Factory Reset.
      if (before != MountedBefore::NO && !save_mounted(kNoteMayFormat))
        ESP_LOGW(TAG, "Couldn't note in NVS that the storage area is being formatted");
      // LittleFS's format writes only its first blocks, so this takes well
      // under a second, not an erase of all 11.5 MiB.
      g_formatted = true;
      if (after_reset)
        g_format_why = "a Factory Reset had erased it";
      else
        g_format_why = area == AreaRead::BLANK ? "it was blank" : "it hadn't mounted since a format began";
      err = mount(part, true);
    } else if (area == AreaRead::UNREADABLE) {
      // The area's first blocks couldn't be read, so whether it holds files
      // is unknown. Formatting could erase them; a later restart may read it.
      g_why_absent = "the storage area couldn't be read, so it was left as it is";
      ESP_LOGE(TAG, "Couldn't read the storage area; left as it is, features that keep files stay hidden");
      return;
    } else if (before == MountedBefore::NO_NOTE) {
      // A file system with no note beside it: NVS was erased (ESPHome's own
      // recovery from damaged settings erases all of it at boot) or the
      // area last mounted under a build that wrote no note. Owner files may
      // be in it, so it is left as it is, the same as below.
      g_why_absent = "the storage area holds files this build couldn't mount, and the settings hold no note on it "
                     "(they may have been erased), so they were left as they are";
      ESP_LOGE(TAG, "The storage area holds a file system that didn't mount, and the settings hold no note on it "
                    "(they may have been erased); left as it is, features that keep files stay hidden (a Factory "
                    "Reset erases it)");
      return;
    } else {
      // A file system that has mounted here before (or NVS couldn't say)
      // didn't mount: a read error, a damaged superblock, or one a later
      // build wrote that this one can't read. A format would lose every file
      // an owner kept, so the area stays absent until a build or a restart
      // can mount it, or a Factory Reset erases it.
      g_why_absent = "the storage area holds files this build couldn't mount, so they were left as they are";
      ESP_LOGE(TAG, "The storage area holds a file system that didn't mount; left as it is, features that keep "
                    "files stay hidden (a Factory Reset erases it)");
      return;
    }
  }
  g_mount_ms = millis() - start;
  // A warning, so it stays in the problem report's ring (GET /gameday/report)
  // after the boot lines have scrolled away.
  if (g_formatted && err == ESP_OK)
    ESP_LOGW(TAG,
             "The storage area didn't mount and %s, so it was formatted in %" PRIu32
             " ms (anything kept there is gone)",
             g_format_why, g_mount_ms);
  if (err != ESP_OK) {
    g_why_absent = "the storage area couldn't be mounted";
    ESP_LOGE(TAG, "Couldn't mount the storage area %s at 0x%" PRIx32 ": %s", part->label, part->address,
             esp_err_to_name(err));
    return;
  }
  // Written once per panel, and again after NVS was erased or a format, which
  // wrote 0 first even over a note of 1. A save that fails is tried again at
  // every boot that mounts; until one lands, a note of 0 lets a boot where
  // the area doesn't mount format it. A failed NVS write is logged here, so
  // the problem report shows it.
  if (note_after_mount(before, g_formatted) && !save_mounted(kNoteMounted))
    ESP_LOGW(TAG, "Couldn't note in NVS that the storage area mounted");
  g_partition = part;
  g_present.store(true, std::memory_order_release);
  g_why_absent = "";
  // At INFO, so a boot log read over USB shows the area on a release build:
  // the logger starts at INFO there, which hides dump_config's CONFIG lines.
  // No used figure here or in dump_config: reading it walks the whole area
  // (space()), and the picture library logs it from its one read a moment
  // later.
  ESP_LOGI(TAG, "Area %s at 0x%" PRIx32 ", %" PRIu32 " KB, mounted at %s in %" PRIu32 " ms", part->label,
           part->address, part->size / 1024, ROOT, g_mount_ms);
}

void StorageComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "Storage:");
  if (!present()) {
    ESP_LOGCONFIG(TAG, "  Absent: %s", g_why_absent);
    return;
  }
  ESP_LOGCONFIG(TAG,
                "  Area: %s at 0x%" PRIx32 ", %" PRIu32 " KB\n"
                "  Mounted at %s in %" PRIu32 " ms%s",
                g_partition->label, g_partition->address, g_partition->size / 1024, ROOT, g_mount_ms,
                g_formatted ? ", formatted first" : "");
}

}  // namespace esphome::storage_area
