// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The panel's one area map (area_map.h): when it is read, and the copy kept
// in the storage area on a board that has one. A panel without one reads the
// map again after each start. The reads are area_map_load.cpp's. Plain file
// calls and no ESPHome includes, so the host tests run it on a folder of the
// computer's (tests/test_area_map.cpp). Main loop only.

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "area_map.h"
#include "poll_timing.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

namespace espn {

// The map is read again this often, and once after each start, for one that
// was made better since. The one it has stays up meanwhile.
constexpr uint32_t kAreaAgainMs = 30u * 24 * 60 * 60 * 1000;
// The wait after the server says it has no map for the area.
constexpr uint32_t kAreaNoneMs = 24u * 60 * 60 * 1000;
// The copy is written this much at a time, one piece a call, so the main loop
// never waits for the whole file.
constexpr size_t kAreaPiece = 4096;

class AreaKeep {
 public:
  AreaKeep() = default;
  AreaKeep(const AreaKeep &) = delete;
  AreaKeep &operator=(const AreaKeep &) = delete;
  ~AreaKeep() { this->stop_save_(); }

  // Once: the folder for the copy, "" for none.
  void setup(const char *dir) {
    if (dir[0] != '\0')
      snprintf(this->path_, sizeof(this->path_), "%s/area.gdam", dir);
  }

  // The map of the area wanted, or nullptr while there is none. The pointer
  // stays good; look at ok(), id() and made() again before each use.
  const AreaMap *map() const { return this->map_.ok() ? &this->map_ : nullptr; }

  // The area the town is in now, or one that isn't ok() with no town. A
  // change drops the old town's map, and its copy once the town is gone or
  // the copy turns out to be another area's. True when the kept copy is
  // this area's and is up now.
  bool want(AreaId id) {
    if (id == this->want_)
      return false;
    this->want_ = id;
    this->stop_save_();
    this->map_ = AreaMap{};
    this->bytes_.reset();
    this->read_ = false;
    this->fail_ms_ = this->wait_ms_ = 0;
    this->fail_.clear();
    if (this->path_[0] == '\0')
      return false;
    if (id.ok() && this->load_())
      return true;
    ::unlink(this->path_);
    return false;
  }
  AreaId wanted() const { return this->want_; }

  bool due(uint32_t now) const {
    if (!this->want_.ok() || (this->fail_ms_ != 0 && now - this->fail_ms_ < this->wait_ms_))
      return false;
    return !this->read_ || now - this->read_ms_ >= kAreaAgainMs;
  }

  // A read for id ended with a whole file in b, which it takes. False when it
  // isn't a map of that area: call failed(). A read for a town that changed
  // meanwhile is dropped, and is no failure.
  bool take(AreaId id, PsBytes &b, uint32_t now) {
    if (id != this->want_)
      return true;
    AreaMap m;
    if (!m.read(b.data(), b.size()) || m.id() != id)
      return false;
    this->read_ = true;
    this->read_ms_ = now;
    this->fail_ms_ = 0;
    this->fail_.clear();
    if (this->bytes_.size() == b.size() && memcmp(this->bytes_.data(), b.data(), b.size()) == 0)
      return true;  // the one it has
    this->stop_save_();
    this->bytes_.swap(b);
    this->map_ = m;
    this->save_ = this->path_[0] != '\0';
    return true;
  }

  // A read for id failed: status is the server's answer, 0 for none. Returns
  // the wait before the next in ms, 0 when the town changed meanwhile.
  uint32_t failed(AreaId id, int status, bool refused, uint32_t retry_after_ms, uint32_t now, uint32_t rnd) {
    if (id != this->want_)
      return 0;
    this->fail_ms_ = now == 0 ? 1 : now;
    this->wait_ms_ = this->fail_.fail(refused, retry_after_ms, rnd);
    if (status == 404)
      this->wait_ms_ = kAreaNoneMs + rnd % (kAreaNoneMs / 4);
    return this->wait_ms_;
  }

  // Writes the next piece of a new map's copy. 0 nothing to do or more to
  // come, 1 the copy is whole, -1 it couldn't be written: the map stays up,
  // and the next start reads it again. A copy cut short by a power loss fails
  // its checksum when it is loaded.
  int save_piece() {
    if (!this->save_)
      return 0;
    if (this->fd_ < 0) {
      ::unlink(this->path_);  // first, so there is never room taken for two
      this->fd_ = ::open(this->path_, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0644);
      this->saved_ = 0;
      if (this->fd_ < 0) {
        this->save_ = false;
        return -1;
      }
      return 0;
    }
    size_t n = this->bytes_.size() - this->saved_;
    if (n > kAreaPiece)
      n = kAreaPiece;
    if (n > 0) {
      if (::write(this->fd_, this->bytes_.data() + this->saved_, n) != (int) n) {
        this->stop_save_();
        return -1;
      }
      this->saved_ += n;
      return 0;
    }
    const bool ok = ::close(this->fd_) == 0;
    this->fd_ = -1;
    this->save_ = false;
    if (!ok)
      ::unlink(this->path_);
    return ok ? 1 : -1;
  }

 private:
  bool load_() {
    struct stat st;
    if (::stat(this->path_, &st) != 0 || st.st_size < (long) kAreaHead || st.st_size > (long) kAreaMaxBytes ||
        !this->bytes_.alloc((size_t) st.st_size))
      return false;
    const int fd = ::open(this->path_, O_RDONLY | O_BINARY);
    size_t got = 0;
    if (fd >= 0) {
      int n;
      while (got < this->bytes_.size() &&
             (n = (int) ::read(fd, this->bytes_.data() + got, this->bytes_.size() - got)) > 0)
        got += (size_t) n;
      ::close(fd);
    }
    AreaMap m;
    if (got != this->bytes_.size() || !m.read(this->bytes_.data(), got) || m.id() != this->want_) {
      this->bytes_.reset();
      return false;
    }
    this->map_ = m;
    return true;
  }
  void stop_save_() {
    this->save_ = false;
    if (this->fd_ < 0)
      return;
    ::close(this->fd_);
    this->fd_ = -1;
    ::unlink(this->path_);
  }

  PsBytes bytes_;  // map_'s file
  AreaMap map_;
  AreaId want_;
  char path_[48]{};
  bool read_{false};  // read from the server since the start, at read_ms_
  uint32_t read_ms_{0};
  uint32_t fail_ms_{0}, wait_ms_{0};
  Backoff fail_;
  bool save_{false};
  int fd_{-1};
  size_t saved_{0};
};

}  // namespace espn
