// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "media_store.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#include <esp_random.h>
#else
#include <random>
#endif

#include "esphome/core/log.h"
#include "picture.h"

namespace esphome::gameday {

static const char *const TAG = "gameday.media";
static const size_t SEND_CHUNK = 4096;

using ::espn::kLibMax;
using ::espn::LibItem;

namespace {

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

// A block of up to 1 MB for checking an upload. PSRAM can be too broken up
// for one that size, and psram_alloc would abort: here the upload is
// refused instead.
uint8_t *big_alloc(size_t size) {
#ifdef ESP_PLATFORM
  return static_cast<uint8_t *>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM));
#else
  return static_cast<uint8_t *>(malloc(size));
#endif
}

uint32_t random_start() {
#ifdef ESP_PLATFORM
  return esp_random();
#else
  return std::random_device{}();
#endif
}

void set_text(std::string &out, const char *text) { out = text; }

}  // namespace

void MediaStore::path_(uint32_t id, uint8_t kind, char *out, size_t n) const {
  snprintf(out, n, "%s/%08x.%s", this->dir_, (unsigned) id, ::espn::pic_kind_name((::espn::PicKind) kind));
}

MediaStore::~MediaStore() {
  this->abort();
  ::espn::psram_free(this->items_);
  ::espn::psram_free(this->send_buf_);
}

bool MediaStore::setup(const char *dir, FreeFn free_bytes, PngCheck png_ok) {
  if (this->ready_ || dir == nullptr || std::strlen(dir) >= sizeof(this->dir_))
    return false;
  std::strcpy(this->dir_, dir);
  this->free_bytes_ = free_bytes;
  this->png_ok_ = png_ok;
  // The list lives in PSRAM: 200 items of 60 bytes.
  this->items_ = static_cast<LibItem *>(::espn::psram_alloc(sizeof(LibItem) * kLibMax));
  for (int i = 0; i < kLibMax; i++)
    new (&this->items_[i]) LibItem();
  this->send_buf_ = static_cast<uint8_t *>(::espn::psram_alloc(SEND_CHUNK));
  char path[64];
  snprintf(path, sizeof(path), "%s/upload.tmp", this->dir_);
  ::unlink(path);  // an upload a restart broke off
  snprintf(path, sizeof(path), "%s/index.tmp", this->dir_);
  ::unlink(path);
  // A fresh library numbers its pictures from a random start, so a browser
  // that cached a file of an earlier library (before a reflash) never gets
  // it for a new picture.
  this->next_id_ = (random_start() & 0x00FFFFFF) | 1;
  snprintf(path, sizeof(path), "%s/index.bin", this->dir_);
  const int fd = ::open(path, O_RDONLY);
  if (fd >= 0) {
    ::espn::LibIndexHead head{};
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
  // A picture whose file is gone or cut short leaves the list.
  int kept = 0;
  for (int i = 0; i < this->count_; i++) {
    LibItem &it = this->items_[i];
    it.name[sizeof(it.name) - 1] = '\0';
    this->path_(it.id, it.kind, path, sizeof(path));
    struct stat st;
    if (it.id != 0 && ::stat(path, &st) == 0 && (size_t) st.st_size == it.bytes)
      this->items_[kept++] = it;
    else
      ESP_LOGW(TAG, "Picture %u has no file: dropped from the list", (unsigned) it.id);
    if (it.id >= this->next_id_)
      this->next_id_ = it.id + 1;
  }
  const bool dropped = kept != this->count_;
  this->count_ = kept;
  this->ready_ = true;
  if (dropped) {
    std::lock_guard<std::mutex> guard(this->lock_);
    this->save_index_();
  }
  ESP_LOGI(TAG, "Media library: %d pictures, %u KB free", this->count_, (unsigned) (this->free_() / 1024));
  return true;
}

bool MediaStore::save_index_() {
  char tmp[64], path[64];
  snprintf(tmp, sizeof(tmp), "%s/index.tmp", this->dir_);
  snprintf(path, sizeof(path), "%s/index.bin", this->dir_);
  this->version_++;  // the list in RAM changed whether or not the file did
  const int fd = ::open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) {
    ESP_LOGW(TAG, "Saving the library's index failed to start (errno %d)", errno);
    return false;
  }
  ::espn::LibIndexHead head{::espn::kLibIndexMagic, ::espn::kLibIndexVersion, (uint16_t) this->count_,
                            this->next_id_, 0};
  const bool ok = write_all(fd, &head, sizeof(head)) && write_all(fd, this->items_, sizeof(LibItem) * this->count_);
  ::close(fd);
  // LittleFS renames atomically: a power cut leaves the old index or the new.
  if (!ok || ::rename(tmp, path) != 0) {
    ESP_LOGW(TAG, "Saving the library's index failed (errno %d)", errno);
    ::unlink(tmp);
    return false;
  }
  return true;
}

int MediaStore::count() const {
  std::lock_guard<std::mutex> guard(this->lock_);
  return this->count_;
}

uint32_t MediaStore::version() const {
  std::lock_guard<std::mutex> guard(this->lock_);
  return this->version_;
}

void MediaStore::each(void (*f)(void *ctx, const LibItem &it), void *ctx) const {
  std::lock_guard<std::mutex> guard(this->lock_);
  for (int i = 0; i < this->count_; i++)
    f(ctx, this->items_[i]);
}

bool MediaStore::next_turn(uint32_t after, LibItem &out) const {
  std::lock_guard<std::mutex> guard(this->lock_);
  const int k = ::espn::lib_next_turn(this->items_, this->count_, after);
  if (k < 0)
    return false;
  out = this->items_[k];
  return true;
}

bool MediaStore::read(uint32_t id, ::espn::PsVector<uint8_t> &out) const {
  LibItem it;
  if (!this->ready_ || !this->find(id, it))
    return false;
#ifdef ESP_PLATFORM
  // PsVector aborts when PSRAM can't give the block; a picture that can't
  // load waits for a turn when there is room.
  if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < (size_t) it.bytes + 1024) {
    ESP_LOGW(TAG, "Picture %u: no %u-byte block free in PSRAM", (unsigned) id, (unsigned) it.bytes);
    return false;
  }
#endif
  char path[64];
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
  if (!this->ready_ || total == 0 || total > ::espn::kLibMaxBytes || !::espn::lib_fits(total, this->free_())) {
    this->up_failed_ = true;  // commit() says which
    return;
  }
  char path[64];
  snprintf(path, sizeof(path), "%s/upload.tmp", this->dir_);
  this->up_fd_ = ::open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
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
  if (this->ready_) {
    char path[64];
    snprintf(path, sizeof(path), "%s/upload.tmp", this->dir_);
    ::unlink(path);
  }
}

std::string MediaStore::commit(const char *name, uint32_t &id) {
  id = 0;
  std::string error;
  char text[96];
  if (!this->ready_) {
    set_text(error, "This panel has no room set aside for a picture library.");
    return error;
  }
  const size_t total = this->up_total_;
  this->up_total_ = 0;  // one commit per begin
  if (total == 0) {
    this->abort();
    set_text(error, "That file is empty.");
    return error;
  }
  if (total > ::espn::kLibMaxBytes) {
    this->abort();
    snprintf(text, sizeof(text), "That file is too big; a picture can be up to %u KB.",
             (unsigned) (::espn::kLibMaxBytes / 1024));
    set_text(error, text);
    return error;
  }
  if (this->up_fd_ < 0 && !::espn::lib_fits(total, this->free_())) {
    this->abort();
    set_text(error, "The library has no room for that file. Delete a picture or two first.");
    return error;
  }
  if (this->up_failed_ || this->up_fd_ < 0 || this->up_bytes_ != total) {
    this->abort();
    set_text(error, "The upload broke off. Try again.");
    return error;
  }
  ::close(this->up_fd_);
  this->up_fd_ = -1;
  if (this->count() >= kLibMax) {
    this->abort();
    snprintf(text, sizeof(text), "The library is full: it keeps %d pictures. Delete one to add another.", kLibMax);
    set_text(error, text);
    return error;
  }
  // Checked whole, in PSRAM: a GIF is played through once, a PNG decoded once.
  char up[64];
  snprintf(up, sizeof(up), "%s/upload.tmp", this->dir_);
  uint8_t *file = big_alloc(total);
  if (file == nullptr) {
    this->abort();
    set_text(error, "The panel is short of memory right now. Try again in a minute.");
    return error;
  }
  const int fd = ::open(up, O_RDONLY);
  const bool got = fd >= 0 && read_all(fd, file, total);
  if (fd >= 0)
    ::close(fd);
  ::espn::PicCheck c;
  if (!got)
    c.error = "The panel couldn't read back that file.";
  else
    c = ::espn::pic_check(file, total, ::espn::kLibMaxBytes, ::espn::kLibMaxFrames);
  if (c.error.empty() && c.info.kind == (uint8_t) ::espn::PicKind::PNG && this->png_ok_ != nullptr &&
      !this->png_ok_(file, total, c.info.w, c.info.h))
    c.error = "That PNG file is damaged.";
  free(file);
  if (!c.error.empty()) {
    this->abort();
    return c.error;
  }
  LibItem it;
  ::espn::lib_set_name(it, name);
  it.kind = c.info.kind;
  it.w = c.info.w;
  it.h = c.info.h;
  it.frames = c.info.frames;
  it.bytes = c.info.bytes;
  it.loop_ms = c.info.loop_ms;
  std::lock_guard<std::mutex> guard(this->lock_);
  it.id = this->next_id_++;
  if (this->next_id_ == 0)
    this->next_id_ = 1;
  char path[64];
  this->path_(it.id, it.kind, path, sizeof(path));
  if (::rename(up, path) != 0) {
    ESP_LOGW(TAG, "Couldn't move the upload to %s (errno %d)", path, errno);
    ::unlink(up);
    set_text(error, "The panel couldn't save that picture.");
    return error;
  }
  this->items_[this->count_++] = it;
  if (!this->save_index_()) {
    this->count_--;
    ::unlink(path);
    set_text(error, "The panel couldn't save that picture.");
    return error;
  }
  id = it.id;
  ESP_LOGI(TAG, "Picture %u saved: %s %ux%u, %u frames, %u bytes, \"%s\"", (unsigned) it.id,
           ::espn::pic_kind_name((::espn::PicKind) it.kind), it.w, it.h, it.frames, (unsigned) it.bytes, it.name);
  return error;
}

bool MediaStore::rename(uint32_t id, const char *name) {
  std::lock_guard<std::mutex> guard(this->lock_);
  for (int i = 0; i < this->count_; i++) {
    if (this->items_[i].id != id)
      continue;
    ::espn::lib_set_name(this->items_[i], name);
    return this->save_index_();
  }
  return false;
}

bool MediaStore::remove(uint32_t id) {
  std::lock_guard<std::mutex> guard(this->lock_);
  for (int i = 0; i < this->count_; i++) {
    if (this->items_[i].id != id)
      continue;
    char path[64];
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

bool MediaStore::send(uint32_t id, bool (*sink)(void *ctx, const uint8_t *data, size_t len), void *ctx) {
  LibItem it;
  if (!this->ready_ || !this->find(id, it))
    return false;
  char path[64];
  this->path_(id, it.kind, path, sizeof(path));
  const int fd = ::open(path, O_RDONLY);
  if (fd < 0)
    return false;
  size_t left = it.bytes;
  bool ok = true;
  while (ok && left > 0) {
    const size_t len = left < SEND_CHUNK ? left : SEND_CHUNK;
    ok = read_all(fd, this->send_buf_, len) && sink(ctx, this->send_buf_, len);
    left -= ok ? len : 0;
  }
  ::close(fd);
  return ok;
}

}  // namespace esphome::gameday
