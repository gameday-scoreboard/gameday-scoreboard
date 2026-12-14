// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "esphome/core/defines.h"  // GAMEDAY_MEDIA, from the gameday component's media option
#include "media_store.h"

#ifdef GAMEDAY_MEDIA

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <new>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <esp_littlefs.h>
#include <esp_random.h>
#include <nvs.h>

#include "esphome/core/log.h"
#include "picture.h"
#include "picture_card.h"

namespace esphome::gameday {

static const char *const TAG = "gameday.media";
static const char *const LABEL = "media";
static const char *const BASE = "/media";
static const char *const INDEX = "/media/index.bin";
static const char *const INDEX_TMP = "/media/index.tmp";
static const char *const UPLOAD = "/media/upload.tmp";
// The store's marker in the settings flash. A factory reset erases the
// settings flash but not the media area, so a library with no marker
// beside it has just been through one.
static const char *const NVS_NAMESPACE = "gd_media";
static const char *const NVS_MARK = "mark";

using ::espn::LibItem;
using ::espn::kLibMax;

namespace {

struct IndexHead {
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  uint32_t next_id;
  uint32_t spare;
};
static_assert(sizeof(IndexHead) == 16, "the index file's header");

bool write_all(int fd, const void *data, size_t len) {
  const uint8_t *p = static_cast<const uint8_t *>(data);
  while (len > 0) {
    const ssize_t n = ::write(fd, p, len);
    if (n <= 0)
      return false;
    p += n;
    len -= (size_t) n;
  }
  return true;
}

bool read_all(int fd, void *data, size_t len) {
  uint8_t *p = static_cast<uint8_t *>(data);
  while (len > 0) {
    const ssize_t n = ::read(fd, p, len);
    if (n <= 0)
      return false;
    p += n;
    len -= (size_t) n;
  }
  return true;
}

bool has_mark() {
  nvs_handle_t h;
  if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK)
    return false;
  uint8_t v = 0;
  const bool ok = nvs_get_u8(h, NVS_MARK, &v) == ESP_OK && v == 1;
  nvs_close(h);
  return ok;
}

void set_mark() {
  nvs_handle_t h;
  if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK)
    return;
  nvs_set_u8(h, NVS_MARK, 1);
  nvs_commit(h);
  nvs_close(h);
}

}  // namespace

void MediaStore::path_(uint32_t id, uint8_t kind, char *out, size_t n) const {
  snprintf(out, n, "%s/%08x.%s", BASE, (unsigned) id, ::espn::pic_kind_name((::espn::PicKind) kind));
}

bool MediaStore::setup() {
  // The list lives in PSRAM: 200 items of 60 bytes.
  this->items_ = static_cast<LibItem *>(::espn::psram_alloc(sizeof(LibItem) * kLibMax));
  for (int i = 0; i < kLibMax; i++)
    new (&this->items_[i]) LibItem();
  esp_vfs_littlefs_conf_t conf = {};
  conf.base_path = BASE;
  conf.partition_label = LABEL;
  // The first boot on the media map finds the area blank and formats it
  // (a few seconds for 11.5 MiB). A build without the area never gets here
  // with one, and this fails with ESP_ERR_NOT_FOUND.
  conf.format_if_mount_failed = true;
  conf.dont_mount = false;
  const esp_err_t err = esp_vfs_littlefs_register(&conf);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "No media area: %s", esp_err_to_name(err));
    return false;
  }
  this->mounted_ = true;
  ::unlink(UPLOAD);  // an upload a restart broke off
  ::unlink(INDEX_TMP);
  // A fresh library numbers its pictures from a random start, so a browser
  // that cached a file of an earlier library (before a reflash) never gets
  // it for a new picture.
  this->next_id_ = (esp_random() & 0x00FFFFFF) | 1;
  const int fd = ::open(INDEX, O_RDONLY);
  if (fd >= 0) {
    IndexHead head{};
    if (read_all(fd, &head, sizeof(head)) && head.magic == ::espn::kLibIndexMagic &&
        head.version == ::espn::kLibIndexVersion && head.count <= kLibMax &&
        read_all(fd, this->items_, sizeof(LibItem) * head.count)) {
      this->count_ = head.count;
      this->next_id_ = head.next_id == 0 ? 1 : head.next_id;
    } else {
      ESP_LOGW(TAG, "The library's index didn't read; starting an empty list");
    }
    ::close(fd);
  }
  // A picture whose file is gone (a power cut between the two writes) leaves the list.
  int kept = 0;
  for (int i = 0; i < this->count_; i++) {
    char path[40];
    this->path_(this->items_[i].id, this->items_[i].kind, path, sizeof(path));
    struct stat st;
    if (::stat(path, &st) == 0 && (size_t) st.st_size == this->items_[i].bytes)
      this->items_[kept++] = this->items_[i];
    else
      ESP_LOGW(TAG, "Picture %u has no file: dropped from the list", (unsigned) this->items_[i].id);
    if (this->items_[i].id >= this->next_id_)
      this->next_id_ = this->items_[i].id + 1;
  }
  const bool dropped = kept != this->count_;
  this->count_ = kept;
  if (!has_mark()) {
    this->after_reset_();
    set_mark();
  } else if (dropped) {
    std::lock_guard<std::mutex> guard(this->lock_);
    this->save_index_();
  }
  ESP_LOGI(TAG, "Media library: %d pictures, %u of %u KB used", this->count_, (unsigned) (this->used() / 1024),
           (unsigned) (this->total() / 1024));
  return true;
}

void MediaStore::after_reset_() {
  std::lock_guard<std::mutex> guard(this->lock_);
  int kept = 0, gone = 0;
  for (int i = 0; i < this->count_; i++) {
    if (this->items_[i].keep) {
      this->items_[kept++] = this->items_[i];
      continue;
    }
    char path[40];
    this->path_(this->items_[i].id, this->items_[i].kind, path, sizeof(path));
    ::unlink(path);
    gone++;
  }
  this->count_ = kept;
  if (gone > 0 || kept > 0)
    ESP_LOGI(TAG, "Factory reset: kept %d pictures, deleted %d", kept, gone);
  this->save_index_();
}

bool MediaStore::save_index_() {
  const int fd = ::open(INDEX_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0)
    return false;
  IndexHead head{::espn::kLibIndexMagic, ::espn::kLibIndexVersion, (uint16_t) this->count_, this->next_id_, 0};
  const bool ok = write_all(fd, &head, sizeof(head)) && write_all(fd, this->items_, sizeof(LibItem) * this->count_);
  ::close(fd);
  // LittleFS renames atomically: a power cut leaves the old index or the new.
  this->version_++;  // the list in RAM changed whether or not the file did
  if (!ok || ::rename(INDEX_TMP, INDEX) != 0) {
    ESP_LOGW(TAG, "Saving the library's index failed (errno %d)", errno);
    ::unlink(INDEX_TMP);
    return false;
  }
  return true;
}

size_t MediaStore::used() const {
  size_t total = 0, used = 0;
  if (!this->mounted_ || esp_littlefs_info(LABEL, &total, &used) != ESP_OK)
    return 0;
  return used;
}

size_t MediaStore::total() const {
  size_t total = 0, used = 0;
  if (!this->mounted_ || esp_littlefs_info(LABEL, &total, &used) != ESP_OK)
    return 0;
  return total;
}

int MediaStore::count() const {
  std::lock_guard<std::mutex> guard(this->lock_);
  return this->count_;
}

int MediaStore::list(LibItem *out, int max) const {
  std::lock_guard<std::mutex> guard(this->lock_);
  const int n = this->count_ < max ? this->count_ : max;
  for (int i = 0; i < n; i++)
    out[i] = this->items_[i];
  return n;
}

bool MediaStore::find(uint32_t id, LibItem &out) const {
  std::lock_guard<std::mutex> guard(this->lock_);
  for (int i = 0; i < this->count_; i++)
    if (this->items_[i].id == id) {
      out = this->items_[i];
      return true;
    }
  return false;
}

void MediaStore::begin(size_t total) {
  this->abort();
  this->up_total_ = total;
  this->up_bytes_ = 0;
  this->up_failed_ = false;
  if (!this->mounted_ || total == 0 || total > ::espn::kLibMaxBytes ||
      !::espn::lib_fits(total, this->total() - this->used())) {
    this->up_failed_ = true;  // commit() says which
    return;
  }
  this->up_fd_ = ::open(UPLOAD, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (this->up_fd_ < 0) {
    ESP_LOGW(TAG, "Couldn't start an upload (errno %d)", errno);
    this->up_failed_ = true;
  }
}

void MediaStore::append(const uint8_t *data, size_t len) {
  if (this->up_failed_ || this->up_fd_ < 0)
    return;
  if (this->up_bytes_ + len > this->up_total_ || !write_all(this->up_fd_, data, len)) {
    ESP_LOGW(TAG, "Upload write failed at %u bytes (errno %d)", (unsigned) this->up_bytes_, errno);
    this->up_failed_ = true;
    return;
  }
  this->up_bytes_ += len;
}

void MediaStore::abort() {
  if (this->up_fd_ >= 0) {
    ::close(this->up_fd_);
    this->up_fd_ = -1;
  }
  ::unlink(UPLOAD);
}

std::string MediaStore::commit(const LibItem &fields, uint32_t &id) {
  id = 0;
  if (!this->mounted_)
    return "This panel has no room set aside for a picture library.";
  if (this->up_total_ > ::espn::kLibMaxBytes) {
    this->abort();
    return "That file is too big; a picture can be up to 1024 KB.";
  }
  if (this->up_total_ > 0 && !::espn::lib_fits(this->up_total_, this->total() - this->used())) {
    this->abort();
    return "The library has no room for that file. Delete a picture or two first.";
  }
  if (this->up_failed_ || this->up_fd_ < 0 || this->up_bytes_ == 0 || this->up_bytes_ != this->up_total_) {
    this->abort();
    return "The upload broke off. Try again.";
  }
  ::close(this->up_fd_);
  this->up_fd_ = -1;
  if (this->count() >= kLibMax) {
    ::unlink(UPLOAD);
    return "The library is full: it keeps 200 pictures. Delete one to add another.";
  }
  // Checked whole, in PSRAM: a GIF is played through once, a PNG decoded once.
  ::espn::PsVector<uint8_t> file(this->up_bytes_);
  const int fd = ::open(UPLOAD, O_RDONLY);
  const bool got = fd >= 0 && read_all(fd, file.data(), file.size());
  if (fd >= 0)
    ::close(fd);
  if (!got) {
    ::unlink(UPLOAD);
    return "The panel couldn't read back that file.";
  }
  ::espn::PicCheck c = ::espn::pic_check(file.data(), file.size(), ::espn::kLibMaxBytes, ::espn::kLibMaxFrames);
  if (c.error.empty() && c.info.kind == (uint8_t) ::espn::PicKind::PNG && !pic_decode_png(file.data(), file.size(), c.info.w, c.info.h))
    c.error = "That PNG file is damaged.";
  ::espn::PsVector<uint8_t>().swap(file);
  if (!c.error.empty()) {
    ::unlink(UPLOAD);
    return c.error;
  }
  LibItem it = fields;
  ::espn::lib_set_name(it, fields.name);
  ::espn::lib_clean_rules(it);
  it.kind = c.info.kind;
  it.w = c.info.w;
  it.h = c.info.h;
  it.frames = c.info.frames;
  it.bytes = c.info.bytes;
  it.loop_ms = c.info.loop_ms;
  std::lock_guard<std::mutex> guard(this->lock_);
  it.id = this->next_id_++;
  char path[40];
  this->path_(it.id, it.kind, path, sizeof(path));
  if (::rename(UPLOAD, path) != 0) {
    ESP_LOGW(TAG, "Couldn't move the upload to %s (errno %d)", path, errno);
    ::unlink(UPLOAD);
    return "The panel couldn't save that picture.";
  }
  this->items_[this->count_++] = it;
  if (!this->save_index_()) {
    this->count_--;
    ::unlink(path);
    return "The panel couldn't save that picture.";
  }
  id = it.id;
  ESP_LOGI(TAG, "Picture %u saved: %s %ux%u, %u frames, %u bytes, \"%s\"; %u KB used", (unsigned) it.id,
           ::espn::pic_kind_name((::espn::PicKind) it.kind), it.w, it.h, it.frames, (unsigned) it.bytes, it.name,
           (unsigned) (this->used() / 1024));
  return "";
}

bool MediaStore::remove(uint32_t id) {
  std::lock_guard<std::mutex> guard(this->lock_);
  for (int i = 0; i < this->count_; i++) {
    if (this->items_[i].id != id)
      continue;
    char path[40];
    this->path_(id, this->items_[i].kind, path, sizeof(path));
    for (int k = i; k + 1 < this->count_; k++)
      this->items_[k] = this->items_[k + 1];
    this->count_--;
    // The list first, then the file: a power cut between leaves a file no
    // list names, which costs room but never shows a missing picture.
    this->save_index_();
    if (::unlink(path) != 0)
      ESP_LOGW(TAG, "Picture %u left its file %s behind (errno %d)", (unsigned) id, path, errno);
    ESP_LOGI(TAG, "Picture %u deleted", (unsigned) id);
    return true;
  }
  return false;
}

bool MediaStore::update(uint32_t id, const LibItem &fields, uint8_t mask) {
  std::lock_guard<std::mutex> guard(this->lock_);
  for (int i = 0; i < this->count_; i++) {
    LibItem &it = this->items_[i];
    if (it.id != id)
      continue;
    if (mask & 1)
      ::espn::lib_set_name(it, fields.name);
    if (mask & 2)
      it.rules = fields.rules;
    if (mask & 4)
      it.tod = fields.tod;
    if (mask & 8) {
      it.month = fields.month;
      it.day = fields.day;
    }
    if (mask & 16)
      it.keep = fields.keep;
    ::espn::lib_clean_rules(it);
    return this->save_index_();
  }
  return false;
}

bool MediaStore::read(uint32_t id, ::espn::PsVector<uint8_t> &out) const {
  LibItem it;
  if (!this->find(id, it))
    return false;
  char path[40];
  this->path_(id, it.kind, path, sizeof(path));
  const int fd = ::open(path, O_RDONLY);
  if (fd < 0)
    return false;
  out.resize(it.bytes);
  const bool ok = read_all(fd, out.data(), out.size());
  ::close(fd);
  if (!ok)
    ::espn::PsVector<uint8_t>().swap(out);
  return ok;
}

}  // namespace esphome::gameday

#else  // no media area in this build

namespace esphome::gameday {
bool MediaStore::setup() { return false; }
size_t MediaStore::used() const { return 0; }
size_t MediaStore::total() const { return 0; }
int MediaStore::count() const { return 0; }
int MediaStore::list(::espn::LibItem *, int) const { return 0; }
bool MediaStore::find(uint32_t, ::espn::LibItem &) const { return false; }
void MediaStore::begin(size_t) {}
void MediaStore::append(const uint8_t *, size_t) {}
std::string MediaStore::commit(const ::espn::LibItem &, uint32_t &id) {
  id = 0;
  return "This panel has no room set aside for a picture library.";
}
void MediaStore::abort() {}
bool MediaStore::remove(uint32_t) { return false; }
bool MediaStore::update(uint32_t, const ::espn::LibItem &, uint8_t) { return false; }
bool MediaStore::read(uint32_t, ::espn::PsVector<uint8_t> &) const { return false; }
}  // namespace esphome::gameday

#endif
