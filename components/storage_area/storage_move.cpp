// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.

// Moves a panel on the older flash map to the one with the storage area, by
// itself, once. An update over Wi-Fi writes only a firmware slot, so without
// this the map changes only over USB. It starts when the firmware has run
// well for a minute (ESPHome's safe mode marks it good), or for three where
// there is no such mark to read (start_good), after the screen has said to
// keep the panel plugged in.
//
//  1. Running from the second slot: the firmware is copied into the first,
//     checked, and the panel restarts into the copy. The old map and the
//     slot it came from are whole until then, so a power cut here starts
//     one of the two.
//  2. Running from the first slot: the partition table's one flash sector is
//     erased and written, and the panel restarts. The settings, the slot
//     choice and the running firmware sit at the same place in both maps, so
//     nothing else is written. A power cut between that erase and the end of
//     the write leaves no table, and the panel needs its firmware put back
//     over USB: the ESP32-S3's bootloader keeps no second copy.
//
// The table is written here and not through ESPHome's allow_partition_access,
// which would also let anyone on the network send a panel a new bootloader or
// table through its update port.
#include "flash_move.h"
#include "storage.h"
#include "storage_component.h"

#include <algorithm>
#include <cinttypes>
#include <cstring>

#include <esp_flash.h>
#include <esp_flash_partitions.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_private/esp_flash_internal.h>
#include <esp_timer.h>
#include <nvs.h>

#include "esphome/components/ota/ota_backend.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::storage_area {

static const char *const TAG = "storage";

static_assert(kTableBytes == ESP_PARTITION_TABLE_MAX_LEN);
static_assert(kTableEntry == sizeof(esp_partition_info_t));

// Copied each loop. Small, so the screen and the web server keep going.
static constexpr size_t COPY_STEP = 2 * kFlashSector;
static constexpr int WRITE_TRIES = 3;

enum class State : uint8_t {
  OFF,         // nothing to do, or no tries left
  WAITING,     // for this start to be known good, any update to end and hold_move() to let go
  WARNING,     // the screen says to keep the panel plugged in
  COPYING,     // the firmware, to the first slot
  TORN,        // the table didn't write, and the next start would find none
  RESTARTING,
};
static constexpr uint32_t WAIT_MS = 1000;  // between looks at whether this start is good, a flash read each
static constexpr uint32_t WARNING_MS = 10000;
static constexpr uint32_t TORN_MS = 5000;  // between tries at writing it again

// All main loop only.
static State g_state = State::OFF;
static uint32_t g_since = 0;              // when the state began, or its last try, millis()
static const uint8_t *g_table = nullptr;  // the map this build was made with
static const esp_partition_t *g_from = nullptr;
static const esp_partition_t *g_to = nullptr;
static size_t g_len = 0;
static size_t g_done = 0;
static uint8_t *g_buf = nullptr;
static bool g_held = true;    // until the gameday component says the screen can carry the warning
static MoveStopped g_stopped = MoveStopped::NO;
static MovePlan g_plan = MovePlan::REFUSED;  // the last one that wasn't refused
static ota::UpdateLock g_lock;  // no update may start while the slots move

// In the area's own NVS namespace (storage.cpp), beside its "mounted" note.
static const char *const NVS_NAMESPACE = "storage";
static const char *const NVS_KEY = "move";

// False when it couldn't be read, which isn't the same as no tries yet.
static bool load_note(uint32_t &v) {
  nvs_handle_t h;
  v = 0;
  esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &h);
  if (err == ESP_OK) {
    err = nvs_get_u32(h, NVS_KEY, &v);
    nvs_close(h);
  }
  return err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND;
}

static bool save_note(uint32_t v) {
  nvs_handle_t h;
  if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK)
    return false;
  const bool ok = nvs_set_u32(h, NVS_KEY, v) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

bool moving() { return g_state >= State::WARNING; }
MoveStopped move_stopped() { return g_stopped; }
bool move_waiting() { return g_state == State::WAITING || g_state == State::WARNING; }
void hold_move(bool hold) { g_held = hold; }

static void set_state(State s) {
  g_state = s;
  g_since = millis();
}

static void free_copy() {
  if (g_buf != nullptr) {
    RAMAllocator<uint8_t> alloc;
    alloc.deallocate(g_buf, COPY_STEP);
    g_buf = nullptr;
  }
  g_from = g_to = nullptr;
}

// What tries p again, for a move that stopped or can't begin.
static MoveStopped tries_again(MovePlan p) {
  uint32_t note;
  return !load_note(note) || move_may_try(note, (uint32_t) App.get_build_time(), p) ? MoveStopped::NEXT_START
                                                                                    : MoveStopped::NEXT_UPDATE;
}

// Stops until the next start, with the panel as it was: on the old map,
// running what it ran.
static void fail(const char *what, esp_err_t err) {
  ESP_LOGE(TAG, "Adding the storage area stopped: %s (%s)", what, esp_err_to_name(err));
  free_copy();
  g_lock.release();
  g_stopped = tries_again(g_plan);
  set_state(State::OFF);
}

static MovePlan plan(const esp_partition_t *run) {
  // 3 KB of table on the heap, only while this looks at it.
  RAMAllocator<uint8_t> alloc;
  uint8_t *now = alloc.allocate(kTableBytes);
  if (now == nullptr)
    return MovePlan::REFUSED;
  MovePlan p = MovePlan::REFUSED;
  uint32_t chip = 0;
  esp_image_metadata_t meta{};
  const esp_partition_pos_t pos = {.offset = run->address, .size = run->size};
  int entries = 0;
  if (esp_flash_read(nullptr, now, ESP_PRIMARY_PARTITION_TABLE_OFFSET, kTableBytes) == ESP_OK &&
      esp_flash_get_size(nullptr, &chip) == ESP_OK && esp_image_get_metadata(&pos, &meta) == ESP_OK &&
      esp_partition_table_verify(reinterpret_cast<const esp_partition_info_t *>(g_table), false, &entries) == ESP_OK) {
    g_len = meta.image_len;
    p = plan_move(now, g_table, run->address, meta.image_len, chip);
  }
  alloc.deallocate(now, kTableBytes);
  return p;
}

// True once this start is known to be good. Until then a restart would go
// back to the firmware in the other slot.
static bool start_is_good(const esp_partition_t *run) {
  esp_ota_img_states_t img = ESP_OTA_IMG_UNDEFINED;
  const bool read = esp_ota_get_state_partition(run, &img) == ESP_OK;
  return start_good(read, img == ESP_OTA_IMG_PENDING_VERIFY, millis());
}

enum class InFlash : uint8_t {
  TORN,    // none, or one written only in part
  OLD,     // a whole one, with its MD5, that isn't this build's
  MOVED,   // this build's
  UNREAD,  // couldn't look, so it may be any of these
};

static InFlash table_in_flash() {
  RAMAllocator<uint8_t> alloc;
  uint8_t *now = alloc.allocate(kTableBytes);
  if (now == nullptr)
    return InFlash::UNREAD;
  InFlash r = InFlash::UNREAD;
  int entries = 0;
  if (esp_flash_read(nullptr, now, ESP_PRIMARY_PARTITION_TABLE_OFFSET, kTableBytes) == ESP_OK) {
    if (memcmp(now, g_table, kTableBytes) == 0) {
      r = InFlash::MOVED;
    } else {
      const auto *info = reinterpret_cast<const esp_partition_info_t *>(now);
      r = table_has_md5(now) && esp_partition_table_verify(info, false, &entries) == ESP_OK ? InFlash::OLD
                                                                                            : InFlash::TORN;
    }
  }
  alloc.deallocate(now, kTableBytes);
  return r;
}

// Erases and writes the table, up to WRITE_TRIES times, and says what is in
// flash after. Only a table that reads back wrong is erased again: one that
// did write would only be put at risk.
static InFlash put_table(esp_err_t &err, uint32_t &took_us) {
  // The part that isn't 0xFF, rounded up to a flash page, in internal RAM:
  // the flash driver would copy it there piece by piece otherwise.
  static constexpr size_t MAX_USED = 512;
  alignas(4) uint8_t table[MAX_USED];
  const size_t used = (table_used(g_table) + 255) & ~size_t{255};
  if (used == 0 || used > MAX_USED) {
    err = ESP_ERR_INVALID_SIZE;
    return InFlash::OLD;
  }
  memcpy(table, g_table, used);
  InFlash now = InFlash::OLD;
  esp_flash_set_dangerous_write_protection(esp_flash_default_chip, false);
  // Nothing goes between the erase and the write: the panel has no table
  // until the write ends.
  for (int i = 0; i < WRITE_TRIES && (now == InFlash::OLD || now == InFlash::TORN); i++) {
    const int64_t start = esp_timer_get_time();
    err = esp_flash_erase_region(nullptr, ESP_PRIMARY_PARTITION_TABLE_OFFSET, kFlashSector);
    if (err == ESP_OK)
      err = esp_flash_write(nullptr, table, ESP_PRIMARY_PARTITION_TABLE_OFFSET, used);
    took_us = (uint32_t) (esp_timer_get_time() - start);
    now = table_in_flash();
  }
  esp_flash_set_dangerous_write_protection(esp_flash_default_chip, true);
  return now;
}

static void write_table() {
  esp_err_t err = ESP_FAIL;
  uint32_t took = 0;
  // After a try that went wrong, a look first: that one may be whole.
  InFlash now = g_state == State::TORN ? table_in_flash() : InFlash::OLD;
  if (now == InFlash::OLD || now == InFlash::TORN) {
    ESP_LOGW(TAG, "Adding the storage area: writing the new flash map");
    now = put_table(err, took);
  }
  if (now == InFlash::OLD) {
    // Nothing was erased, so the old map is still there.
    fail("writing the new flash map", err);
    return;
  }
  if (now != InFlash::MOVED) {
    // The panel runs on from its slot, and its next start may find no good
    // table. No restart from here, only more tries. The restarts for lost
    // Wi-Fi (offline_restart.h) and for setup left unfinished
    // (gd_setup_window in gameday-common.yaml) wait, and on_shutdown() tries
    // once more before any other.
    ESP_LOGE(TAG, "The new flash map didn't write (%s). Don't unplug the panel; trying again", esp_err_to_name(err));
    set_state(State::TORN);
    return;
  }
  save_note(0);  // moved: the tries are done with
  ESP_LOGW(TAG, "Added the storage area: the flash map took %" PRIu32 " us. Restarting", took);
  g_lock.hold_until_reboot();
  set_state(State::RESTARTING);
  App.safe_reboot();
}

// An owner's restart (Reboot, Reset Wi-Fi, a factory reset, another panel
// size) with the table still torn: the last chance to write it.
void StorageComponent::on_shutdown() {
  if (g_state != State::TORN)
    return;
  if (table_in_flash() != InFlash::TORN)
    return;
  esp_err_t err = ESP_FAIL;
  uint32_t took = 0;
  put_table(err, took);
}

static void copy_some() {
  if (g_done < g_len) {
    const size_t n = std::min(COPY_STEP, g_len - g_done);
    esp_err_t err = esp_partition_erase_range(g_to, g_done, COPY_STEP);
    if (err == ESP_OK)
      err = esp_partition_read(g_from, g_done, g_buf, n);
    if (err == ESP_OK)
      err = esp_partition_write(g_to, g_done, g_buf, n);
    if (err != ESP_OK) {
      fail("copying the firmware", err);
      return;
    }
    g_done += n;
    return;
  }
  // The image carries its own checksum and SHA-256, and the copy has to
  // pass both before the panel is told to start it.
  esp_image_metadata_t meta{};
  const esp_partition_pos_t pos = {.offset = g_to->address, .size = g_to->size};
  esp_err_t err = esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta);
  if (err == ESP_OK)
    err = esp_ota_set_boot_partition(g_to);
  if (err != ESP_OK) {
    fail("checking the firmware's copy", err);
    return;
  }
  free_copy();
  ESP_LOGW(TAG, "Adding the storage area: the firmware is copied to the first slot. Restarting");
  g_lock.hold_until_reboot();
  set_state(State::RESTARTING);
  App.safe_reboot();
}

void StorageComponent::move_setup_() {
  g_table = this->table_;
  const esp_partition_t *run = esp_ota_get_running_partition();
  const uint32_t build = (uint32_t) App.get_build_time();
  uint32_t note;
  const bool counted = load_note(note);
  const MovePlan p = g_table == nullptr || run == nullptr ? MovePlan::REFUSED : plan(run);
  if (p == MovePlan::REFUSED) {
    ESP_LOGW(TAG, "This panel's flash map can't take a storage area over Wi-Fi, or couldn't be read");
    // This firmware counts a try only once the map fitted, so with one counted
    // it was the read that failed, and the storage still isn't added. A panel
    // whose map never fitted has none, and stays silent.
    if (g_table != nullptr && run != nullptr && move_tries(note, build) > 0)
      g_stopped = tries_again(plan_by_slot(g_table, run->address));
    return;
  }
  g_plan = p;
  if (!counted) {
    ESP_LOGW(TAG, "Adding the storage area: couldn't read how often it was tried; the next start tries again");
    g_stopped = MoveStopped::NEXT_START;
    return;
  }
  if (!move_may_try(note, build, p)) {
    ESP_LOGW(TAG, "Adding the storage area didn't work in %u tries; the next update tries again",
             move_tries(note, build));
    g_stopped = MoveStopped::NEXT_UPDATE;
    return;
  }
  set_state(State::WAITING);
}

// Begins the copy or writes the table, whichever this panel needs next.
static void begin() {
  const esp_partition_t *run = esp_ota_get_running_partition();
  const uint32_t build = (uint32_t) App.get_build_time();
  // Counted before anything is written, so a try that ends in a crash or a
  // power cut counts too.
  uint32_t note;
  if (!load_note(note) || !save_note(move_note(build, move_tries(note, build) + 1))) {
    fail("counting the try", ESP_FAIL);
    return;
  }
  const MovePlan p = plan(run);
  if (p == MovePlan::REFUSED) {
    fail("this panel's flash map doesn't fit, or couldn't be read", ESP_ERR_NOT_SUPPORTED);
    return;
  }
  g_plan = p;
  if (p == MovePlan::WRITE) {
    // A panel told to start its other slot next would find no firmware
    // there on the new map.
    if (esp_ota_get_boot_partition() != run) {
      const esp_err_t err = esp_ota_set_boot_partition(run);
      if (err != ESP_OK) {
        fail("choosing the slot to start", err);
        return;
      }
    }
    write_table();
    return;
  }
  RAMAllocator<uint8_t> alloc;
  g_buf = alloc.allocate(COPY_STEP);
  g_from = run;
  g_to = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
  g_done = 0;
  if (g_buf == nullptr || g_to == nullptr) {
    fail("no memory for the copy", ESP_ERR_NO_MEM);
    return;
  }
  ESP_LOGW(TAG, "Adding the storage area: copying the firmware to the first slot, %u KB", (unsigned) (g_len / 1024));
  set_state(State::COPYING);
}

void StorageComponent::loop() {
  switch (g_state) {
    case State::WAITING:
      // An update being installed goes first; its restart comes back here.
      if (millis() - g_since < WAIT_MS)
        return;
      g_since = millis();
      if (!g_held && start_is_good(esp_ota_get_running_partition()) && g_lock.try_acquire())
        set_state(State::WARNING);
      return;
    case State::WARNING:
      if (g_held) {
        // Nothing is written yet. The warning starts over once it can.
        g_lock.release();
        set_state(State::WAITING);
      } else if (millis() - g_since >= WARNING_MS) {
        begin();
      }
      return;
    case State::COPYING:
      copy_some();
      return;
    case State::TORN:
      if (millis() - g_since >= TORN_MS)
        write_table();
      return;
    default:
      this->disable_loop();
  }
}

}  // namespace esphome::storage_area
