// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "media_store.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <dirent.h>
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
// refused instead. It is made per upload and freed at once, not kept: a
// 1 MB block held for months would take PSRAM the ESPN reads and logos use
// for an upload that comes a few times a year.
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

// A picture file's id from its name (8 hex digits, a dot, gif or png), else 0.
uint32_t file_id(const char *name) {
  if (std::strlen(name) != 12 || (std::strcmp(name + 8, ".gif") != 0 && std::strcmp(name + 8, ".png") != 0))
    return 0;
  uint32_t id = 0;
  for (int i = 0; i < 8; i++) {
    const char c = name[i];
    const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
    if (v < 0)
      return 0;
    id = id << 4 | (uint32_t) v;
  }
  return id;
}

#ifdef ESP_PLATFORM
int unlink_file(const char *path) { return ::unlink(path); }
#else
int unlink_file(const char *path) {
  return esphome::gameday::media_unlink_hook != nullptr ? esphome::gameday::media_unlink_hook(path) : ::unlink(path);
}
#endif

}  // namespace

#ifndef ESP_PLATFORM
int (*media_unlink_hook)(const char *path) = nullptr;
#endif

void MediaStore::path_(uint32_t id, uint8_t kind, char *out, size_t n) const {
  snprintf(out, n, "%s/%08x.%s", this->dir_, (unsigned) id, ::espn::pic_kind_name((::espn::PicKind) kind));
}

MediaStore::~MediaStore() {
  this->abort();
  ::espn::psram_free(this->items_);
  ::espn::psram_free(this->send_buf_);
}

bool MediaStore::setup(const char *dir, SpaceFn space_fn, PngCheck png_ok) {
  if (this->ready_ || dir == nullptr || std::strlen(dir) >= sizeof(this->dir_))
    return false;
  std::strcpy(this->dir_, dir);
  this->space_fn_ = space_fn;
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
  char bad[64];
  snprintf(bad, sizeof(bad), "%s/index.bad", this->dir_);
  // The list is known when the index read cleanly, or when there is none
  // (a new library). Otherwise the picture files are kept: an index this
  // build can't read (a read error, or one a later release wrote) is set
  // aside as index.bad, and the files stay for a start or a build that can.
  int count = 0;
  uint32_t next = this->next_id_;
  const int got = this->read_index_(path, this->items_, count, next);
  if (got == 1) {
    this->count_ = count;
    this->next_id_ = next;
  }
  const bool known = got == 1 || got == -ENOENT;
  // A list an earlier start set aside that reads cleanly now (its open
  // failed once, say) joins this one: its pictures not listed go ahead
  // of the ones that are, which were added after them.
  int taken = 0;
  bool bad_whole = false;  // index.bad read, and every picture in it is listed now
  {
    LibItem *old = static_cast<LibItem *>(::espn::psram_alloc(sizeof(LibItem) * kLibMax));
    int nold = 0;
    uint32_t old_next = 0;
    if (this->read_index_(bad, old, nold, old_next) == 1) {
      bad_whole = true;
      // The ones to take back, gathered at the front of old.
      for (int j = 0; j < nold; j++) {
        bool listed = old[j].id == 0;
        for (int i = 0; i < this->count_ && !listed; i++)
          listed = this->items_[i].id == old[j].id;
        for (int i = 0; i < taken && !listed; i++)
          listed = old[i].id == old[j].id;
        if (listed)
          continue;
        if (this->count_ + taken >= kLibMax) {
          bad_whole = false;
          continue;
        }
        old[taken++] = old[j];
      }
      // They were added first, so they go first.
      std::memmove(this->items_ + taken, this->items_, sizeof(LibItem) * this->count_);
      std::memcpy(this->items_, old, sizeof(LibItem) * taken);
      this->count_ += taken;
      if (old_next > this->next_id_)
        this->next_id_ = old_next;
      ESP_LOGW(TAG, "Took back %d pictures from the index an earlier start set aside%s", taken,
               bad_whole ? "" : "; the library is full, so the rest stay set aside");
    }
    ::espn::psram_free(old);
  }
  if (!known) {
    if (got < 0)
      ESP_LOGW(TAG, "The library's index didn't open or read (errno %d)", -got);
    else
      ESP_LOGW(TAG, "The library's index didn't read: a damaged file, or one a later release wrote");
    // With the index not set aside, the first save would replace it and a
    // later start would take its pictures for strays, so the library stays
    // off until a start that can set it aside. Any pictures taken back
    // from an older index.bad are saved below, before anything else; if
    // that save fails, the older list is lost (its files stay) once this
    // rename replaces it, which takes two failed starts and a failed save.
    if (::rename(path, bad) != 0) {
      ESP_LOGW(TAG, "Couldn't keep the index as index.bad (errno %d); the library is off until the next start", errno);
      return false;
    }
    ESP_LOGW(TAG, "Kept it as index.bad with every picture file");
  }
  // A picture whose file is gone or cut short leaves the list. A file that
  // couldn't be looked up (a flash read error) may still be there, so its
  // picture stays, and this start removes no strays.
  int kept = 0;
  bool unsure = false;
  for (int i = 0; i < this->count_; i++) {
    LibItem &it = this->items_[i];
    it.name[sizeof(it.name) - 1] = '\0';
    this->path_(it.id, it.kind, path, sizeof(path));
    struct stat st;
    const int err = it.id == 0 ? ENOENT : ::stat(path, &st) == 0 ? 0 : errno;
    if (err == 0 && (size_t) st.st_size == it.bytes) {
      this->items_[kept++] = it;
    } else if (err != 0 && err != ENOENT) {
      ESP_LOGW(TAG, "Picture %u's file couldn't be looked up (errno %d): kept", (unsigned) it.id, err);
      this->items_[kept++] = it;
      unsure = true;
    } else {
      ESP_LOGW(TAG, "Picture %u has no file: dropped from the list", (unsigned) it.id);
    }
    if (it.id >= this->next_id_)
      this->next_id_ = it.id + 1;
  }
  const bool changed = kept != this->count_ || taken > 0;
  this->count_ = kept;
  this->listed_.store(kept, std::memory_order_relaxed);
  this->ready_ = true;
  bool saved = true;
  if (changed) {
    std::lock_guard<std::mutex> guard(this->lock_);
    saved = this->save_index_();
  }
  // index.bad goes once every picture in it is in a saved list. (Set
  // aside on this start, it is the unread index instead, and stays.)
  if (known && bad_whole && saved && ::unlink(bad) == 0)
    ESP_LOGW(TAG, "Removed index.bad: its pictures are in the list");
  // Files no list names go only while no unread index is kept (with one,
  // they may be the pictures it lists) and every listed file was looked
  // up. An index.bad whose lookup fails any other way counts as kept.
  struct stat bad_st;
  const bool bad_gone = ::stat(bad, &bad_st) != 0 && errno == ENOENT;
  if (known && !unsure && bad_gone)
    this->remove_strays_();
  // The one read of the area's space, after every file setup removes is
  // gone, with the index's size as it stands for the saves that follow.
  struct stat idx_st;
  snprintf(path, sizeof(path), "%s/index.bin", this->dir_);
  this->index_bytes_ = ::stat(path, &idx_st) == 0 ? (size_t) idx_st.st_size : 0;
  size_t room;
  if (this->free_(room))
    ESP_LOGI(TAG, "Media library: %d pictures, %u KB free", this->count_, (unsigned) (room / 1024));
  else
    ESP_LOGW(TAG, "Media library: %d pictures, free space unread", this->count_);
  return true;
}

// Reads an index file into `into` (kLibMax items, or nullptr to only
// check it): 1 when it read cleanly with this build's magic and version, 0
// when it read but isn't such a list (damaged, cut short, or a later
// release's), else minus the errno of the failed open or read. count and
// next_id change only on 1.
int MediaStore::read_index_(const char *path, LibItem *into, int &count, uint32_t &next_id) const {
  const int fd = ::open(path, O_RDONLY);
  if (fd < 0)
    return errno > 0 ? -errno : -EIO;
  // read_all stops at the end of the file without touching errno, so only
  // a read error leaves it set.
  errno = 0;
  ::espn::LibIndexHead head{};
  bool ok = read_all(fd, &head, sizeof(head)) && head.magic == ::espn::kLibIndexMagic &&
            head.version == ::espn::kLibIndexVersion && head.count <= kLibMax;
  if (ok && into != nullptr) {
    ok = read_all(fd, into, sizeof(LibItem) * head.count);
  } else if (ok) {
    LibItem chunk[4];
    for (uint32_t left = head.count; ok && left > 0;) {
      const uint32_t n = left < 4 ? left : 4;
      ok = read_all(fd, chunk, sizeof(LibItem) * n);
      left -= n;
    }
  }
  const int err = errno;
  ::close(fd);
  if (!ok)
    return err > 0 ? -err : 0;
  count = head.count;
  next_id = head.next_id == 0 ? 1 : head.next_id;
  return 1;
}

// The owner emptied the library, so an index set aside on an earlier
// start that this build can't read (damaged, or a later release's) goes
// too: the next start then removes the files it listed, which no one could
// delete from the page. One that reads is joined back at the next start,
// and one that fails to open or read is kept: it may read next time.
// The kept space figure isn't moved, so it stays high by the file's blocks
// until the next read: an error toward full, never toward room.
void MediaStore::drop_unread_index_() {
  char bad[64];
  snprintf(bad, sizeof(bad), "%s/index.bad", this->dir_);
  int count = 0;
  uint32_t next = 0;
  if (this->read_index_(bad, nullptr, count, next) == 0 && ::unlink(bad) == 0)
    ESP_LOGW(TAG, "Removed index.bad with the last picture: files no list names go at the next start");
}

bool MediaStore::id_taken_(uint32_t id) const {
  char path[64];
  struct stat st;
  for (uint8_t kind : {(uint8_t) ::espn::PicKind::GIF, (uint8_t) ::espn::PicKind::PNG}) {
    this->path_(id, kind, path, sizeof(path));
    if (::stat(path, &st) == 0)
      return true;
  }
  return false;
}

// A picture file no list names (an index that didn't read, or a power cut
// between a file's move and the index's save) only takes room the owner
// can't free from the page, so it goes.
void MediaStore::remove_strays_() {
  // One file a pass, each removed after the folder is closed: LittleFS can
  // skip an entry when a file goes while the folder is being read.
  char path[64];
  int gone = 0;
  for (int pass = 0; pass <= kLibMax; pass++) {
    DIR *d = ::opendir(this->dir_);
    if (d == nullptr)
      break;
    path[0] = '\0';
    for (struct dirent *e = ::readdir(d); e != nullptr && path[0] == '\0'; e = ::readdir(d)) {
      const uint32_t id = file_id(e->d_name);
      if (id == 0)
        continue;
      bool listed = false;
      for (int i = 0; i < this->count_ && !listed; i++) {
        char name[16];
        snprintf(name, sizeof(name), "%08x.%s", (unsigned) this->items_[i].id,
                 ::espn::pic_kind_name((::espn::PicKind) this->items_[i].kind));
        listed = std::strcmp(name, e->d_name) == 0;
      }
      if (listed)
        continue;
      snprintf(path, sizeof(path), "%s/%.12s", this->dir_, e->d_name);
      if (id >= this->next_id_)
        this->next_id_ = id + 1;
    }
    ::closedir(d);
    if (path[0] == '\0' || ::unlink(path) != 0)
      break;
    gone++;
  }
  if (gone > 0)
    ESP_LOGW(TAG, "Removed %d picture files no list named", gone);
}

static bool skipped(const uint32_t *skip, int nskip, uint32_t id) {
  for (int k = 0; k < nskip; k++)
    if (skip[k] == id)
      return true;
  return false;
}

bool MediaStore::save_index_(const uint32_t *skip, int nskip) {
  char tmp[64], path[64];
  snprintf(tmp, sizeof(tmp), "%s/index.tmp", this->dir_);
  snprintf(path, sizeof(path), "%s/index.bin", this->dir_);
  this->version_++;  // the list in RAM changed whether or not the file did
  const int fd = ::open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) {
    ESP_LOGW(TAG, "Saving the library's index failed to start (errno %d)", errno);
    return false;
  }
  ::espn::LibIndexHead head{::espn::kLibIndexMagic, ::espn::kLibIndexVersion, (uint16_t) (this->count_ - nskip),
                            this->next_id_, 0};
  bool ok = write_all(fd, &head, sizeof(head));
  // The kept items in runs between the skipped ones, one write a run.
  int run = 0;
  for (int i = 0; ok && i <= this->count_; i++) {
    if (i < this->count_ && !skipped(skip, nskip, this->items_[i].id))
      continue;
    if (i > run)
      ok = write_all(fd, this->items_ + run, sizeof(LibItem) * (i - run));
    run = i + 1;
  }
  // LittleFS writes the file's last block at close, so a close that fails
  // means the file is short.
  const bool closed = ::close(fd) == 0;
  // LittleFS renames atomically: a power cut leaves the old index or the new.
  if (!ok || !closed || ::rename(tmp, path) != 0) {
    ESP_LOGW(TAG, "Saving the library's index failed (errno %d)", errno);
    ::unlink(tmp);
    return false;
  }
  const size_t now = sizeof(head) + sizeof(LibItem) * (size_t) head.count;
  this->used_moved_(this->index_bytes_, now);
  this->index_bytes_ = now;
  return true;
}

void MediaStore::used_moved_(size_t was, size_t now) {
  const size_t gone = ::espn::lib_file_bytes(was), added = ::espn::lib_file_bytes(now);
  this->used_ = this->used_ > gone ? this->used_ - gone : 0;
  this->used_ += added;
  if (this->used_ > this->total_)
    this->used_ = this->total_;
}

bool MediaStore::read_space_() {
  // The read walks the area under LittleFS's lock, so it runs outside this
  // one: the main loop's find() never waits on it. Only the web server task
  // changes the files after setup, and this runs on it (or in setup), so
  // nothing moves the figure between the read and its keeping, but for the
  // main loop finishing a delete its read held up (retry_removes). A read
  // that fails leaves the kept figure as it was.
  size_t t = 0, u = 0;
  if (this->space_fn_ == nullptr || !this->space_fn_(t, u))
    return false;
  std::lock_guard<std::mutex> guard(this->lock_);
  this->total_ = t;
  this->used_ = u < t ? u : t;
  this->space_read_ = true;
  this->shares_off_ = 0;
  return true;
}

bool MediaStore::space(size_t &total, size_t &used) {
  total = used = 0;
  {
    std::lock_guard<std::mutex> guard(this->lock_);
    if (this->space_read_) {
      total = this->total_;
      used = this->used_;
      return true;
    }
  }
  // Not read yet, or the last read failed.
  if (!this->read_space_())
    return false;
  std::lock_guard<std::mutex> guard(this->lock_);
  total = this->total_;
  used = this->used_;
  return true;
}

bool MediaStore::free_(size_t &free) {
  size_t total, used;
  free = 0;
  if (!this->space(total, used))
    return false;
  free = total - used;
  return true;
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

int MediaStore::try_next_turn(uint32_t after, const ::espn::LibNow &now, LibItem &out) const {
  std::unique_lock<std::mutex> guard(this->lock_, std::try_to_lock);
  if (!guard.owns_lock())
    return -1;
  const int k = ::espn::lib_next_turn(this->items_, this->count_, after, now);
  if (k < 0)
    return 0;
  out = this->items_[k];
  return 1;
}

int MediaStore::try_next_with(uint32_t after, uint8_t rule, LibItem &out, uint32_t *version) const {
  std::unique_lock<std::mutex> guard(this->lock_, std::try_to_lock);
  if (!guard.owns_lock())
    return -1;
  if (version != nullptr)
    *version = this->version_;
  const int k = ::espn::lib_next_with(this->items_, this->count_, after, rule);
  if (k < 0)
    return 0;
  out = this->items_[k];
  return 1;
}

bool MediaStore::try_time_turn(::espn::LibTime &t, int32_t now, bool free, ::espn::LibTime::Turn &turn,
                               LibItem &out) const {
  std::unique_lock<std::mutex> guard(this->lock_, std::try_to_lock);
  if (!guard.owns_lock())
    return false;
  turn = t.turn(this->items_, this->count_, now, free);
  if (turn.index >= 0)
    out = this->items_[turn.index];
  return true;
}

bool MediaStore::read(const LibItem &it, ::espn::PsBytes &out) {
  out.reset();
  Load load;
  if (!this->load_start(it, load) || this->load_piece(load, it.bytes) != 1)
    return false;
  out.swap(load.file);
  return true;
}

void MediaStore::Load::clear() {
  this->it = LibItem{};
  this->held.store(0, std::memory_order_relaxed);
  this->file.reset();
  this->done = 0;
}

bool MediaStore::load_start(const LibItem &it, Load &load) const {
  load.clear();
  if (!this->ready_ || it.id == 0 || it.bytes == 0)
    return false;
#ifdef ESP_PLATFORM
  // A picture that can't load waits for a turn when there is room, and
  // leaves PSRAM a little for the reads and logos.
  if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < (size_t) it.bytes + 1024) {
    ESP_LOGW(TAG, "Picture %u: no %u-byte block free in PSRAM", (unsigned) it.id, (unsigned) it.bytes);
    return false;
  }
#endif
  // Another task can take the room after that check, so the block is
  // asked for in a way that can fail.
  if (!load.file.alloc(it.bytes)) {
    ESP_LOGW(TAG, "Picture %u: its %u-byte block went before it was taken", (unsigned) it.id, (unsigned) it.bytes);
    return false;
  }
  load.it = it;
  load.held.store(it.bytes, std::memory_order_relaxed);
  return true;
}

int MediaStore::load_piece(Load &load, size_t most) {
  if (!load.active())
    return -1;
  const size_t left = load.file.size() - load.done;
  if (left == 0)
    return 1;
  const size_t n = left < most ? left : most;
  char path[64];
  this->path_(load.it.id, load.it.kind, path, sizeof(path));
  const int fd = ::open(path, O_RDONLY);
  bool ok = fd >= 0;
  if (ok && load.done > 0)
    ok = ::lseek(fd, (off_t) load.done, SEEK_SET) == (off_t) load.done;
  if (ok)
    ok = read_all(fd, load.file.data() + load.done, n);
  if (fd >= 0) {
    ::close(fd);
    // A delete that came during the piece couldn't remove this file.
    this->retry_removes(false);
  }
  if (!ok) {
    load.clear();
    return -1;
  }
  load.done += n;
  return load.done == load.file.size() ? 1 : 0;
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

int MediaStore::try_find(uint32_t id, LibItem &out) const {
  std::unique_lock<std::mutex> guard(this->lock_, std::try_to_lock);
  if (!guard.owns_lock())
    return -1;
  for (int i = 0; i < this->count_; i++)
    if (this->items_[i].id == id) {
      out = this->items_[i];
      return 1;
    }
  return 0;
}

void MediaStore::begin(size_t total) {
  this->abort();
  this->up_total_ = total;
  this->up_bytes_ = 0;
  this->up_failed_ = false;
  size_t room = 0;
  this->up_unread_ = this->ready_ && !this->free_(room);
  // Close to full: read the area afresh (lib_tight). The kept figure is low
  // by at most the metadata shares deletes took off since the last read
  // (LittleFS may keep that metadata), so the check counts them as used.
  // A read that fails keeps the figure.
  size_t off = 0;
  {
    std::lock_guard<std::mutex> guard(this->lock_);
    off = this->shares_off_;
  }
  if (this->ready_ && !this->up_unread_ && total > 0 && ::espn::lib_tight(total, room > off ? room - off : 0) &&
      this->read_space_())
    this->free_(room);
  if (!this->ready_ || total == 0 || total > ::espn::kLibMaxBytes || this->up_unread_ ||
      !::espn::lib_fits(total, room)) {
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

bool MediaStore::commit(const char *name, uint32_t &id, char *err, size_t n) {
  id = 0;
  err[0] = '\0';
  if (!this->ready_) {
    snprintf(err, n, "%s", "This panel has no room set aside for a picture library.");
    return false;
  }
  const size_t total = this->up_total_;
  this->up_total_ = 0;  // one commit per begin
  if (total == 0) {
    this->abort();
    snprintf(err, n, "%s", "That file is empty.");
    return false;
  }
  if (total > ::espn::kLibMaxBytes) {
    this->abort();
    snprintf(err, n, "That file is too big; a picture can be up to %u KB.", (unsigned) (::espn::kLibMaxBytes / 1024));
    return false;
  }
  if (this->up_fd_ < 0) {
    // A free space that didn't read is never taken for a full library.
    size_t room = 0;
    if (this->up_unread_ || !this->free_(room)) {
      this->abort();
      snprintf(err, n, "%s", "The panel couldn't read its storage area. Try again.");
      return false;
    }
    if (!::espn::lib_fits(total, room)) {
      this->abort();
      snprintf(err, n, "%s", "The library has no room for that file. Delete a picture or two first.");
      return false;
    }
  }
  if (this->up_failed_ || this->up_fd_ < 0 || this->up_bytes_ != total) {
    this->abort();
    snprintf(err, n, "%s", "The upload broke off. Try again.");
    return false;
  }
  ::close(this->up_fd_);
  this->up_fd_ = -1;
  if (this->count() >= kLibMax) {
    this->abort();
    snprintf(err, n, "The library is full: it keeps %d pictures. Delete one to add another.", kLibMax);
    return false;
  }
  // Checked whole, in PSRAM: a GIF is played through once, a PNG decoded once.
  char up[64];
  snprintf(up, sizeof(up), "%s/upload.tmp", this->dir_);
  uint8_t *file = big_alloc(total);
  if (file == nullptr) {
    this->abort();
    snprintf(err, n, "%s", "The panel is short of memory right now. Try again in a minute.");
    return false;
  }
  const int fd = ::open(up, O_RDONLY);
  const bool got = fd >= 0 && read_all(fd, file, total);
  if (fd >= 0)
    ::close(fd);
  ::espn::PicCheck c;
  if (!got)
    snprintf(err, n, "%s", "The panel couldn't read back that file.");
  else
    c = ::espn::pic_check(file, total, ::espn::kLibMaxBytes, ::espn::kLibMaxFrames);
  if (!c.error.empty())
    snprintf(err, n, "%s", c.error.c_str());
  else if (got && c.info.kind == (uint8_t) ::espn::PicKind::PNG && this->png_ok_ != nullptr &&
           !this->png_ok_(file, total, c.info.w, c.info.h))
    snprintf(err, n, "%s", "That PNG file is damaged.");
  free(file);
  if (err[0] != '\0') {
    this->abort();
    return false;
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
  // An id whose file is still there (kept from an index that didn't read)
  // is skipped, so no upload ever replaces an owner's file.
  char path[64];
  do {
    it.id = this->next_id_++;
    if (this->next_id_ == 0)
      this->next_id_ = 1;
  } while (this->id_taken_(it.id));
  this->path_(it.id, it.kind, path, sizeof(path));
  if (::rename(up, path) != 0) {
    ESP_LOGW(TAG, "Couldn't move the upload to %s (errno %d)", path, errno);
    ::unlink(up);
    snprintf(err, n, "%s", "The panel couldn't save that picture.");
    return false;
  }
  this->items_[this->count_++] = it;
  if (!this->save_index_()) {
    this->count_--;
    ::unlink(path);
    snprintf(err, n, "%s", "The panel couldn't save that picture.");
    return false;
  }
  this->listed_.store(this->count_, std::memory_order_relaxed);
  // used_moved_ clamps the sum to the area's size, so the share added
  // first never leaves the figure out of range.
  this->used_ += ::espn::kLibMetaShare;
  this->used_moved_(0, it.bytes);
  id = it.id;
  ESP_LOGI(TAG, "Picture %u saved: %s %ux%u, %u frames, %u bytes, \"%s\"", (unsigned) it.id,
           ::espn::pic_kind_name((::espn::PicKind) it.kind), it.w, it.h, it.frames, (unsigned) it.bytes, it.name);
  return true;
}

MediaStore::Change MediaStore::change(uint32_t id, const ::espn::LibChange &c, const char **why) {
  std::lock_guard<std::mutex> guard(this->lock_);
  for (int i = 0; i < this->count_; i++) {
    if (this->items_[i].id != id)
      continue;
    const LibItem old = this->items_[i];
    if (!::espn::lib_change(this->items_[i], c, why))
      return Change::REFUSED;
    if (this->save_index_())
      return Change::SAVED;
    this->items_[i] = old;  // as the saved list still has it
    return Change::NOT_SAVED;
  }
  return Change::NO_PICTURE;
}

bool MediaStore::remove(uint32_t id) { return this->remove_many(&id, 1) == 1; }

int MediaStore::remove_many(const uint32_t *ids, int n, bool *saved) {
  if (saved != nullptr)
    *saved = true;
  if (n > ::espn::kLibRemoveBatch)
    n = ::espn::kLibRemoveBatch;
  // The listed ones among ids, with their kinds for the file names.
  uint32_t gone[::espn::kLibRemoveBatch];
  uint8_t kind[::espn::kLibRemoveBatch];
  size_t bytes[::espn::kLibRemoveBatch];
  int found = 0;
  {
    std::lock_guard<std::mutex> guard(this->lock_);
    for (int j = 0; j < n; j++) {
      if (skipped(gone, found, ids[j]))
        continue;  // named twice
      for (int i = 0; i < this->count_; i++)
        if (this->items_[i].id == ids[j]) {
          gone[found] = ids[j];
          bytes[found] = this->items_[i].bytes;
          kind[found++] = this->items_[i].kind;
          break;
        }
    }
    if (found == 0)
      return 0;
    // The list first, then the files: a power cut between leaves files no
    // list names, which the next start removes. A list that didn't save
    // keeps every picture, here and after a restart.
    if (!this->save_index_(gone, found)) {
      if (saved != nullptr)
        *saved = false;
      return 0;
    }
    int k = 0;
    for (int i = 0; i < this->count_; i++)
      if (!skipped(gone, found, this->items_[i].id))
        this->items_[k++] = this->items_[i];
    this->count_ = k;
    this->listed_.store(k, std::memory_order_relaxed);
    if (k == 0)
      this->drop_unread_index_();
  }
  // Out of the lock: ids are never reused, so nothing else touches these.
  // A file left behind keeps its room in the kept figure until it goes.
  size_t freed = 0, shares = 0;
  bool kept = false;
  for (int j = 0; j < found; j++) {
    char path[64];
    this->path_(gone[j], kind[j], path, sizeof(path));
    const int why = unlink_file(path) == 0 ? 0 : errno;
    if (why == 0) {
      freed += ::espn::lib_file_bytes(bytes[j]) + ::espn::kLibMetaShare;
      shares += ::espn::kLibMetaShare;
    } else if (why == EBUSY && this->keep_stuck_(gone[j], kind[j], bytes[j])) {
      // The main loop is reading it (a turn or Show now): it goes, and its
      // room comes off the figure, when the read ends.
      kept = true;
      ESP_LOGI(TAG, "Picture %u deleted; its file is being read and goes when the read ends", (unsigned) gone[j]);
      continue;
    } else {
      // Any other failure, or no slot left: the next start removes files no
      // list names.
      ESP_LOGW(TAG, "Picture %u left its file %s behind until the next start (errno %d)", (unsigned) gone[j], path,
               why);
    }
    ESP_LOGI(TAG, "Picture %u deleted", (unsigned) gone[j]);
  }
  if (freed > 0) {
    std::lock_guard<std::mutex> guard(this->lock_);
    this->used_ = this->used_ > freed ? this->used_ - freed : 0;
    this->shares_off_ += shares;
  }
  // A read that closed between the failed unlink and keep_stuck_() tried
  // before the file was kept, so this one finishes it.
  if (kept)
    this->retry_removes();
  return found;
}

bool MediaStore::keep_stuck_(uint32_t id, uint8_t kind, size_t bytes) {
  std::lock_guard<std::mutex> guard(this->lock_);
  const int n = this->stuck_n_.load(std::memory_order_relaxed);
  if (n >= kStuckMax)
    return false;
  this->stuck_id_[n] = id;
  this->stuck_kind_[n] = kind;
  this->stuck_bytes_[n] = bytes;
  this->stuck_n_.store(n + 1, std::memory_order_relaxed);
  return true;
}

void MediaStore::retry_removes(bool wait) {
  if (this->stuck_n_.load(std::memory_order_relaxed) == 0)
    return;
  std::unique_lock<std::mutex> guard(this->lock_, std::defer_lock);
  if (wait)
    guard.lock();
  else if (!guard.try_lock())
    return;
  const int n = this->stuck_n_.load(std::memory_order_relaxed);
  int k = 0;
  for (int i = 0; i < n; i++) {
    char path[64];
    this->path_(this->stuck_id_[i], this->stuck_kind_[i], path, sizeof(path));
    const int why = unlink_file(path) == 0 ? 0 : errno;
    if (why == 0) {
      // Its room comes off the kept figure now. On the main loop this can
      // land during a read of the area's space (read_space_, which walks
      // outside lock_), and that read's figure may still count the file:
      // high by one picture, which the next read near full puts right.
      const size_t freed = ::espn::lib_file_bytes(this->stuck_bytes_[i]) + ::espn::kLibMetaShare;
      this->used_ = this->used_ > freed ? this->used_ - freed : 0;
      this->shares_off_ += ::espn::kLibMetaShare;
      ESP_LOGI(TAG, "Picture %u's file is gone now", (unsigned) this->stuck_id_[i]);
      continue;
    }
    if (why == ENOENT)
      continue;  // removed some other way, its room with it
    if (why != EBUSY) {
      // Not a read in the way: the next start removes it.
      ESP_LOGW(TAG, "Picture %u left its file %s behind until the next start (errno %d)",
               (unsigned) this->stuck_id_[i], path, why);
      continue;
    }
    // Still open: kept for the next try, without a log line each time.
    this->stuck_id_[k] = this->stuck_id_[i];
    this->stuck_bytes_[k] = this->stuck_bytes_[i];
    this->stuck_kind_[k++] = this->stuck_kind_[i];
  }
  this->stuck_n_.store(k, std::memory_order_relaxed);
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
