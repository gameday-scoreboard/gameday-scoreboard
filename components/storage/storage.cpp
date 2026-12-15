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

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::storage {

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
  if (esp_littlefs_partition_info(g_partition, &total_bytes, &used_bytes) == ESP_OK)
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

// True when block 0 or block 1 of the area starts with a LittleFS superblock
// (storage_path.h). False for a blank area or one holding an old app slot's
// bytes, and when neither block could be read.
static bool holds_file_system(const esp_partition_t *part) {
  static constexpr size_t BLOCK = 4096;  // LittleFS's block here: one flash sector
  for (size_t block = 0; block < 2; block++) {
    unsigned char start[16];
    if (esp_partition_read(part, block * BLOCK, start, sizeof(start)) == ESP_OK &&
        has_littlefs_magic(start, sizeof(start)))
      return true;
  }
  return false;
}

static esp_err_t mount(const esp_partition_t *part, bool format) {
  esp_vfs_littlefs_conf_t conf = {};
  conf.base_path = ROOT;
  conf.partition = part;
  conf.format_if_mount_failed = format;
  return esp_vfs_littlefs_register(&conf);
}

void StorageComponent::setup() {
  // Found by its data subtype, not its label: the map names it "storage",
  // and test panels moved by an earlier build named the same area "media".
  // There is at most one LittleFS area in any of this firmware's maps.
  const esp_partition_t *part =
      esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_LITTLEFS, nullptr);
  if (part == nullptr) {
    g_why_absent = "no storage area in this panel's flash map";
    ESP_LOGI(TAG, "No storage area in this panel's flash map; features that keep files stay hidden");
    return;
  }
  const uint32_t start = millis();
  esp_err_t err = mount(part, false);
  if (err == ESP_FAIL && !holds_file_system(part)) {
    // A blank area (a new unit after the factory flash erased the chip) or
    // one holding an old app slot's bytes (a panel moved to this map) has no
    // file system yet. LittleFS's format writes only its first blocks, so
    // this takes well under a second, not an erase of all 11.5 MiB.
    g_formatted = true;
    err = mount(part, true);
  } else if (err == ESP_FAIL) {
    // A file system is there but didn't mount: a read error, a damaged
    // superblock, or one a later build wrote that this one can't read. A
    // format would lose every file an owner kept, so the area stays absent
    // until a build or a restart can mount it.
    g_why_absent = "the storage area holds files this build couldn't mount, so they were left as they are";
    ESP_LOGE(TAG, "The storage area holds a file system that didn't mount; left as it is, features that keep "
                  "files stay hidden");
    return;
  }
  g_mount_ms = millis() - start;
  // A warning, so it stays in the problem report's ring (GET /gameday/report)
  // after the boot lines have scrolled away.
  if (g_formatted && err == ESP_OK)
    ESP_LOGW(TAG, "The storage area didn't mount, so it was formatted in %" PRIu32 " ms (anything kept there is gone)",
             g_mount_ms);
  if (err != ESP_OK) {
    g_why_absent = "the storage area couldn't be mounted";
    ESP_LOGE(TAG, "Couldn't mount the storage area %s at 0x%" PRIx32 ": %s", part->label, part->address,
             esp_err_to_name(err));
    return;
  }
  g_partition = part;
  g_present.store(true, std::memory_order_release);
  g_why_absent = "";
  // At INFO, so a boot log read over USB shows the area on a release build:
  // the logger starts at INFO there, which hides dump_config's CONFIG lines.
  size_t t, u;
  if (space(t, u))
    ESP_LOGI(TAG, "Area %s at 0x%" PRIx32 ", %" PRIu32 " KB, mounted at %s in %" PRIu32 " ms, %u KB used", part->label,
             part->address, part->size / 1024, ROOT, g_mount_ms, (unsigned) (u / 1024));
  else
    ESP_LOGI(TAG, "Area %s at 0x%" PRIx32 ", %" PRIu32 " KB, mounted at %s in %" PRIu32 " ms; used space couldn't be read",
             part->label, part->address, part->size / 1024, ROOT, g_mount_ms);
}

void StorageComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "Storage:");
  if (!present()) {
    ESP_LOGCONFIG(TAG, "  Absent: %s", g_why_absent);
    return;
  }
  size_t t, u;
  if (!space(t, u)) {
    ESP_LOGCONFIG(TAG, "  Area: %s at 0x%" PRIx32 ", mounted at %s; used space couldn't be read",
                  g_partition->label, g_partition->address, ROOT);
    return;
  }
  ESP_LOGCONFIG(TAG,
                "  Area: %s at 0x%" PRIx32 ", %" PRIu32 " KB\n"
                "  Mounted at %s in %" PRIu32 " ms%s\n"
                "  Used: %u of %u KB",
                g_partition->label, g_partition->address, g_partition->size / 1024, ROOT, g_mount_ms,
                g_formatted ? ", formatted first" : "", (unsigned) (u / 1024), (unsigned) (t / 1024));
}

}  // namespace esphome::storage
