// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "flash_map.h"

#include "esphome/components/ota/ota_backend.h"
#include "esphome/components/ota/ota_backend_esp_idf.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include <esp_attr.h>
#include <esp_flash.h>
#include <esp_flash_partitions.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <algorithm>
#include <cstring>

#ifndef USE_OTA_PARTITIONS
#error "flash_map needs allow_partition_access: true on the esphome OTA platform"
#endif

namespace esphome {
namespace flash_map {

static const char *const TAG = "flash_map";

// The running image is copied this much per loop, so the panel keeps
// drawing and answering while it copies (a 64 KB step held the loop about
// half a second in IDF's erase timings for this flash; 32 KB keeps it near
// a quarter). PSRAM buffer, allocated only for the copy.
static constexpr size_t COPY_STEP = 32 * 1024;

// Steps of this boot and the ones before it, kept through a restart.
static constexpr uint32_t RTC_MARK = 0x464D4150;  // "FMAP"
static constexpr size_t LOG_LINES = 8;
static constexpr size_t LOG_LINE = 64;
struct StepLog {
  uint32_t mark;
  uint32_t boot;  // counts boots since the log was first written
  uint32_t next;  // the next line to write, mod LOG_LINES
  char lines[LOG_LINES][LOG_LINE];
};
RTC_NOINIT_ATTR static StepLog step_log;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

// Main-task copy state: what is copied where, and how far it got.
static const esp_partition_t *copy_src = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
static const esp_partition_t *copy_dst = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
static size_t copy_len = 0;                        // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
static size_t copy_done = 0;                       // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
static uint8_t *copy_buf = nullptr;                // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
static ota::UpdateLock copy_lock;                  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

static const char *state_name(uint8_t s) {
  static const char *const NAMES[] = {"checking", "same", "waiting", "moving", "refused", "failed"};
  return s < sizeof(NAMES) / sizeof(NAMES[0]) ? NAMES[s] : "?";
}

static const esp_partition_info_t *entries(const uint8_t *table) {
  return reinterpret_cast<const esp_partition_info_t *>(table);
}

// The entry of this type and subtype, or nullptr.
static const esp_partition_info_t *find(const uint8_t *table, uint8_t type, uint8_t subtype) {
  const esp_partition_info_t *e = entries(table);
  for (size_t i = 0; i < ESP_PARTITION_TABLE_MAX_ENTRIES && e[i].magic == ESP_PARTITION_MAGIC; i++) {
    if (e[i].type == type && e[i].subtype == subtype)
      return &e[i];
  }
  return nullptr;
}

// The app entry with the lowest offset, the slot the move runs from.
static const esp_partition_info_t *first_app(const uint8_t *table) {
  const esp_partition_info_t *e = entries(table), *best = nullptr;
  for (size_t i = 0; i < ESP_PARTITION_TABLE_MAX_ENTRIES && e[i].magic == ESP_PARTITION_MAGIC; i++) {
    if (e[i].type == ESP_PARTITION_TYPE_APP && (best == nullptr || e[i].pos.offset < best->pos.offset))
      best = &e[i];
  }
  return best;
}

static const esp_partition_t *app_at(uint32_t address) {
  const esp_partition_t *found = nullptr;
  esp_partition_iterator_t it = esp_partition_find(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, nullptr);
  while (it != nullptr) {
    const esp_partition_t *p = esp_partition_get(it);
    if (p->address == address) {
      found = p;
      break;
    }
    it = esp_partition_next(it);
  }
  esp_partition_iterator_release(it);
  return found;
}

void FlashMap::step_(const char *fmt, ...) {
  char line[LOG_LINE];
  int n = snprintf(line, sizeof line, "b%" PRIu32 " ", step_log.boot);
  va_list args;
  va_start(args, fmt);
  vsnprintf(line + n, sizeof line - n, fmt, args);
  va_end(args);
  ESP_LOGI(TAG, "%s", line);
  memcpy(step_log.lines[step_log.next % LOG_LINES], line, sizeof line);
  step_log.next = (step_log.next + 1) % LOG_LINES;
}

void FlashMap::fail_(State state, const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  vsnprintf(this->why_, sizeof this->why_, fmt, args);
  va_end(args);
  this->state_ = state;
  ESP_LOGE(TAG, "%s: %s", state_name((uint8_t) state), this->why_);
  this->step_("%s: %.48s", state_name((uint8_t) state), this->why_);
}

bool FlashMap::read_flash_table_() {
  esp_err_t err =
      esp_flash_read(nullptr, this->flash_table_, ESP_PRIMARY_PARTITION_TABLE_OFFSET, ESP_PARTITION_TABLE_MAX_LEN);
  if (err != ESP_OK) {
    this->fail_(State::FAILED, "reading the table in flash (err 0x%X)", err);
    return false;
  }
  return true;
}

bool FlashMap::check_tables_() {
  int n = 0;
  if (esp_partition_table_verify(entries(this->table_), true, &n) != ESP_OK) {
    this->fail_(State::REFUSED, "the table this build carries does not verify");
    return false;
  }
  // The settings, the boot slot choice and the radio calibration stay where
  // they are, so the new table finds them as they were.
  static const struct {
    uint8_t subtype;
    const char *name;
    bool required;
  } KEEP[] = {{ESP_PARTITION_SUBTYPE_DATA_OTA, "otadata", true},
              {ESP_PARTITION_SUBTYPE_DATA_NVS, "nvs", true},
              {ESP_PARTITION_SUBTYPE_DATA_PHY, "phy_init", false}};
  for (const auto &k : KEEP) {
    const esp_partition_info_t *now = find(this->flash_table_, ESP_PARTITION_TYPE_DATA, k.subtype);
    const esp_partition_info_t *to = find(this->table_, ESP_PARTITION_TYPE_DATA, k.subtype);
    if (now == nullptr && to == nullptr && !k.required)
      continue;
    if (now == nullptr || to == nullptr || now->pos.offset != to->pos.offset || now->pos.size != to->pos.size) {
      this->fail_(State::REFUSED, "%s moves or is missing", k.name);
      return false;
    }
  }
  const esp_partition_info_t *slot = first_app(this->table_);
  if (slot == nullptr || app_at(slot->pos.offset) == nullptr) {
    this->fail_(State::REFUSED, "no app slot today where the new first slot starts");
    return false;
  }
  uint32_t run_off = 0;
  size_t run_len = 0;
  ota::get_running_app_position(run_off, run_len);
  if (run_len == 0 || run_len > slot->pos.size || run_len > app_at(slot->pos.offset)->size) {
    this->fail_(State::REFUSED, "running image (%u bytes) does not fit the first slot", (unsigned) run_len);
    return false;
  }
  uint32_t chip = 0;
  esp_flash_get_size(nullptr, &chip);
  const esp_partition_info_t *e = entries(this->table_);
  for (size_t i = 0; i < ESP_PARTITION_TABLE_MAX_ENTRIES && e[i].magic == ESP_PARTITION_MAGIC; i++) {
    if (e[i].pos.offset + e[i].pos.size > chip) {
      this->fail_(State::REFUSED, "the new table runs past the %" PRIu32 " byte flash", chip);
      return false;
    }
  }
  return true;
}

// A line is kept only if it is printable text ending inside its slot. The
// release firmware runs between a move and the way back, and its own
// RTC_NOINIT variables can sit where this build keeps the log, so a line
// can come back damaged while the mark survives (61dd00, 12/13: /flashmap
// answered with a control character after a release had run).
static bool line_ok(const char *line) {
  for (size_t i = 0; i < LOG_LINE; i++) {
    if (line[i] == '\0')
      return true;
    if (line[i] < 0x20 || line[i] > 0x7E || line[i] == '"' || line[i] == '\\')
      return false;
  }
  return false;
}

void FlashMap::setup() {
  if (step_log.mark != RTC_MARK || step_log.boot > 1000000) {
    memset(&step_log, 0, sizeof step_log);
    step_log.mark = RTC_MARK;
  }
  step_log.next %= LOG_LINES;
  for (auto &line : step_log.lines) {
    if (!line_ok(line))
      memset(line, 0, LOG_LINE);
  }
  step_log.boot++;
  RAMAllocator<uint8_t> alloc;
  this->flash_table_ = alloc.allocate(ESP_PARTITION_TABLE_MAX_LEN);
  if (this->flash_table_ == nullptr) {
    this->fail_(State::FAILED, "no memory for the table");
    return;
  }
  if (!this->read_flash_table_())
    return;
  const esp_partition_t *run = esp_ota_get_running_partition();
  if (memcmp(this->flash_table_, this->table_, ESP_PARTITION_TABLE_MAX_LEN) == 0) {
    this->state_ = State::SAME;
    this->step_("on the target map, running %s at 0x%" PRIX32, run ? run->label : "?", run ? run->address : 0);
  } else if (this->check_tables_()) {
    this->state_ = State::WAITING;
    this->step_("old map, running %s at 0x%" PRIX32 ", move in %" PRIu32 " s", run ? run->label : "?",
                run ? run->address : 0, this->move_after_ / 1000);
  }
  if (this->base_ != nullptr)
    this->base_->add_handler(this);
}

void FlashMap::loop() {
  if (this->state_ == State::MOVING && copy_dst != nullptr) {
    this->copy_to_first_slot_();
    return;
  }
  if (this->state_ != State::WAITING)
    return;
  if (!this->auto_move_ && !this->move_requested_)
    return;
  if (millis() < this->move_after_)
    return;
  const esp_partition_t *run = esp_ota_get_running_partition();
  esp_ota_img_states_t img = ESP_OTA_IMG_UNDEFINED;
  if (run == nullptr || esp_ota_get_state_partition(run, &img) == ESP_OK) {
    // Safe mode marks the boot good after it has run a while; until then a
    // restart could roll it back, so nothing moves.
    if (img == ESP_OTA_IMG_PENDING_VERIFY)
      return;
  }
  if (run == nullptr) {
    this->fail_(State::FAILED, "no running partition");
    return;
  }
  this->state_ = State::MOVING;
  const esp_partition_info_t *slot = first_app(this->table_);
  if (run->address == slot->pos.offset) {
    this->write_table_();
    return;
  }
  // Step 2: into the first slot first, under the old table.
  if (!copy_lock.try_acquire()) {
    this->state_ = State::WAITING;  // an update is running; try again later
    return;
  }
  uint32_t run_off = 0;
  ota::get_running_app_position(run_off, copy_len);
  copy_src = run;
  copy_dst = app_at(slot->pos.offset);
  copy_done = 0;
  RAMAllocator<uint8_t> alloc;
  copy_buf = alloc.allocate(COPY_STEP);
  if (copy_buf == nullptr) {
    copy_lock.release();
    copy_dst = nullptr;
    this->fail_(State::FAILED, "no memory for the copy");
    return;
  }
  this->step_("copying %s to %s, %u bytes", run->label, copy_dst->label, (unsigned) copy_len);
}

void FlashMap::copy_to_first_slot_() {
  if (copy_done < copy_len) {
    size_t n = std::min(COPY_STEP, copy_len - copy_done);
    esp_err_t err = esp_partition_erase_range(copy_dst, copy_done, COPY_STEP);
    if (err == ESP_OK)
      err = esp_partition_read(copy_src, copy_done, copy_buf, n);
    if (err == ESP_OK)
      err = esp_partition_write(copy_dst, copy_done, copy_buf, n);
    if (err != ESP_OK) {
      copy_lock.release();
      copy_dst = nullptr;
      this->fail_(State::FAILED, "copy at 0x%X (err 0x%X)", (unsigned) copy_done, err);
      return;
    }
    copy_done += n;
    return;
  }
  RAMAllocator<uint8_t> alloc;
  alloc.deallocate(copy_buf, COPY_STEP);
  copy_buf = nullptr;
  // The image carries its own checksum and SHA-256; the copy has to pass
  // both before the next boot is pointed at it.
  esp_image_metadata_t meta{};
  const esp_partition_pos_t pos = {.offset = copy_dst->address, .size = copy_dst->size};
  if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) != ESP_OK) {
    copy_lock.release();
    copy_dst = nullptr;
    this->fail_(State::FAILED, "the copy does not verify");
    return;
  }
  esp_err_t err = esp_ota_set_boot_partition(copy_dst);
  if (err != ESP_OK) {
    copy_lock.release();
    copy_dst = nullptr;
    this->fail_(State::FAILED, "pointing the boot at the copy (err 0x%X)", err);
    return;
  }
  this->step_("copy checked, restarting into %s", copy_dst->label);
  copy_lock.hold_until_reboot();
  App.safe_reboot();
}

void FlashMap::write_table_() {
  // Step 3. ESPHome's backend checks the table again (an app slot for the
  // running image, otadata, nvs) before it erases anything.
  this->step_("writing the new table");
  auto backend = ota::make_ota_backend();
  ota::OTAResponseTypes r = backend->begin(ESP_PARTITION_TABLE_MAX_LEN, ota::OTA_TYPE_UPDATE_PARTITION_TABLE);
  if (r == ota::OTA_RESPONSE_OK) {
    // write() takes a mutable buffer; the read copy isn't needed any more.
    memcpy(this->flash_table_, this->table_, ESP_PARTITION_TABLE_MAX_LEN);
    r = backend->write(this->flash_table_, ESP_PARTITION_TABLE_MAX_LEN);
  }
  if (r == ota::OTA_RESPONSE_OK)
    r = backend->end();
  if (r != ota::OTA_RESPONSE_OK) {
    backend->abort();
    // Past the checks the backend has shut NVS down, so settings can't be
    // saved until a restart; a failure that early left the old table.
    this->fail_(State::FAILED, "table update answered 0x%02X, restarting", (unsigned) r);
    App.safe_reboot();
    return;
  }
  this->step_("table written, restarting");
  App.safe_reboot();
}

// The path without its query, read in place (as gameday.cpp does: url_to()
// would copy it into a 513-byte buffer on the web server task's stack).
bool FlashMap::canHandle(AsyncWebServerRequest *request) const {
  const char *uri = static_cast<httpd_req_t *>(*request)->uri;
  const char *query = strchr(uri, '?');
  size_t len = query != nullptr ? (size_t) (query - uri) : strlen(uri);
  return len == 9 && strncmp(uri, "/flashmap", 9) == 0;
}

// Appends to a fixed buffer; n stops short of size so out stays terminated.
static void append(char *out, size_t size, size_t &n, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void append(char *out, size_t size, size_t &n, const char *fmt, ...) {
  if (n + 1 >= size)
    return;
  va_list args;
  va_start(args, fmt);
  int w = vsnprintf(out + n, size - n, fmt, args);
  va_end(args);
  if (w > 0)
    n += std::min((size_t) w, size - 1 - n);
}

void FlashMap::handleRequest(AsyncWebServerRequest *request) {
  if (request->method() == HTTP_POST) {
    if (request->arg("move") == "1" && this->state_ == State::WAITING)
      this->move_requested_ = true;
    request->send(200, "application/json", this->move_requested_ ? "{\"move\":true}" : "{\"move\":false}");
    return;
  }
  // One answer, about 1.5 KB with eight steps, built in a PSRAM buffer made
  // on the first request and kept (only the web server task uses it).
  static constexpr size_t OUT_SIZE = 2560;
  static char *out = nullptr;
  if (out == nullptr) {
    RAMAllocator<char> alloc;
    out = alloc.allocate(OUT_SIZE);
    if (out == nullptr) {
      request->send(500, "text/plain", "no memory");
      return;
    }
  }
  const esp_partition_t *run = esp_ota_get_running_partition();
  size_t n = 0;
  bool same = this->flash_table_ != nullptr &&
              memcmp(this->flash_table_, this->table_, ESP_PARTITION_TABLE_MAX_LEN) == 0;
  append(out, OUT_SIZE, n, "{\"state\":\"%s\",\"why\":\"%s\",\"target\":%s,\"running\":{\"label\":\"%s\",\"offset\":%" PRIu32
      ",\"size\":%" PRIu32 "},\"table\":[",
      state_name((uint8_t) this->state_), this->why_, same ? "true" : "false", run ? run->label : "",
      run ? run->address : 0, run ? run->size : 0);
  if (this->flash_table_ != nullptr) {
    const esp_partition_info_t *e = entries(this->flash_table_);
    for (size_t i = 0; i < ESP_PARTITION_TABLE_MAX_ENTRIES && e[i].magic == ESP_PARTITION_MAGIC; i++) {
      char label[17];
      memcpy(label, e[i].label, 16);
      label[16] = '\0';
      append(out, OUT_SIZE, n, "%s{\"label\":\"%s\",\"type\":%u,\"subtype\":%u,\"offset\":%" PRIu32 ",\"size\":%" PRIu32 "}",
          i ? "," : "", label, e[i].type, e[i].subtype, e[i].pos.offset, e[i].pos.size);
    }
  }
  append(out, OUT_SIZE, n, "],\"copied\":%u,\"steps\":[", (unsigned) copy_done);
  bool first = true;
  for (size_t i = 0; i < LOG_LINES; i++) {
    const char *line = step_log.lines[(step_log.next + i) % LOG_LINES];
    if (line[0] == '\0')
      continue;
    append(out, OUT_SIZE, n, "%s\"%.*s\"", first ? "" : ",", (int) strnlen(line, LOG_LINE), line);
    first = false;
  }
  append(out, OUT_SIZE, n, "]}");
  request->send(200, "application/json", out);
}

void FlashMap::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Flash map:\n"
                "  State: %s\n"
                "  Auto move: %s, after %" PRIu32 " s",
                state_name((uint8_t) this->state_), YESNO(this->auto_move_), this->move_after_ / 1000);
  if (this->flash_table_ == nullptr)
    return;
  const esp_partition_info_t *e = entries(this->flash_table_);
  for (size_t i = 0; i < ESP_PARTITION_TABLE_MAX_ENTRIES && e[i].magic == ESP_PARTITION_MAGIC; i++) {
    ESP_LOGCONFIG(TAG, "  %-8.16s type %u/0x%02X at 0x%07" PRIX32 ", 0x%07" PRIX32 " bytes", e[i].label, e[i].type,
                  e[i].subtype, e[i].pos.offset, e[i].pos.size);
  }
}

}  // namespace flash_map
}  // namespace esphome
