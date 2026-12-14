// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

#include "media_lib.h"
#include "psram.h"

namespace esphome::gameday {

// The media library's files (media_lib.h): a LittleFS area named "media"
// in the partition table, mounted at /media, holding one file per picture
// and an index of what each is and when it plays. A build whose map has no
// such area (MoonHub75) never mounts it, and the picture card keeps its
// four pictures in the settings flash (picture_card.h) as before.
//
// Shared data: the index (items_, count_, next_id_) is written by the web
// server task (uploads, deletes, rule changes) and read by the main loop
// (the picture card) and the web server task (the list), under lock_. The
// upload's file (up_fd_, up_bytes_, up_total_, up_error_) belongs to the
// web server task alone. LittleFS has its own lock for the files.
class MediaStore {
 public:
  // Main loop, once: mounts the area (formatting it the first time, on a
  // panel just moved to the media map) and reads the index. After a
  // factory reset (the settings flash lost the store's marker), deletes
  // every picture not marked to keep.
  bool setup();
  bool mounted() const { return this->mounted_; }

  // Any task.
  size_t used() const;
  size_t total() const;
  int count() const;
  // Copies up to max items into out; returns how many.
  int list(::espn::LibItem *out, int max) const;
  bool find(uint32_t id, ::espn::LibItem &out) const;
  // Changes with every change to the list, so a reader copies it only then.
  uint32_t version() const {
    std::lock_guard<std::mutex> guard(this->lock_);
    return this->version_;
  }

  // Web server task: an upload, in pieces as they arrive. begin() takes the
  // body's length; append() writes each piece straight to a file, so no
  // buffer the size of the file is ever held; commit() checks the file and
  // adds it, "" when kept, else what to tell the owner.
  void begin(size_t total);
  void append(const uint8_t *data, size_t len);
  std::string commit(const ::espn::LibItem &fields, uint32_t &id);
  void abort();

  bool remove(uint32_t id);
  // Sets the fields of id's item that mask names (bits: 1 name, 2 rules,
  // 4 time, 8 date, 16 keep).
  bool update(uint32_t id, const ::espn::LibItem &fields, uint8_t mask);
  // The file as uploaded, into PSRAM.
  bool read(uint32_t id, ::espn::PsVector<uint8_t> &out) const;

 protected:
  bool save_index_();  // under lock_
  void path_(uint32_t id, uint8_t kind, char *out, size_t n) const;
  void after_reset_();

  bool mounted_{false};
  mutable std::mutex lock_;
  ::espn::LibItem *items_{nullptr};  // kLibMax of them, in PSRAM
  int count_{0};
  uint32_t next_id_{1};
  uint32_t version_{1};

  int up_fd_{-1};
  size_t up_total_{0}, up_bytes_{0};
  bool up_failed_{false};
};

}  // namespace esphome::gameday
