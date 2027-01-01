// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

#include "media_lib.h"
#include "psram.h"

namespace esphome::gameday {

// The media library's files (media_lib.h): one file per picture and an
// index of what each is, in a folder of the storage area
// (components/storage_area, /storage/media). A build or a flash map with no
// storage area never calls setup(), and the store stays empty.
//
// Only plain file calls (open, write, rename, unlink, stat), so the host
// tests run it on a folder of the computer's (tests/test_media_store.cpp).
//
// Shared data: the index (items_, count_, next_id_, version_) is written by
// the web server task (uploads, renames, deletes) and read by the main loop
// and the web server task, under lock_. The upload's file (up_fd_,
// up_bytes_, up_total_, up_failed_) and send_buf_ belong to the web server
// task alone. LittleFS has its own lock for the files.
//
// The storage area's size and used bytes are read once (space_fn, which on
// the panel walks every block of the area under LittleFS's lock: 1.25 s
// with 164 pictures, measured 12/16) and then kept: each picture saved, each
// picture deleted and each save of the index moves the used figure by the
// blocks LittleFS gives that file (lib_file_bytes), plus each picture's
// share of the folder's metadata (kLibMetaShare). So the list and each
// upload answer from memory. The folder's metadata moves in whole blocks
// as it fills and empties, so the figure can be a few blocks off what a
// walk would say (the 64 KB reserve covers that); it assumes the library
// is the only writer in the area, and a restart reads it afresh. Folder
// metadata that stays after deletes can leave it low, by at most the
// shares deletes took off since the last read, so an upload that would
// come close to full with those counted as used reads the area afresh
// first (lib_tight).
class MediaStore {
 public:
  // The storage area's size and used bytes, or false when they couldn't be
  // read. The firmware passes storage_area::space; the host tests numbers they
  // set.
  using SpaceFn = bool (*)(size_t &total, size_t &used);
  // Checks that a PNG of w x h decodes (picture_card.cpp); null skips it.
  using PngCheck = bool (*)(const uint8_t *data, size_t size, uint32_t w, uint32_t h);

  MediaStore() = default;
  MediaStore(const MediaStore &) = delete;
  MediaStore &operator=(const MediaStore &) = delete;
  // The panel's store lives as long as the firmware; the host tests make several.
  ~MediaStore();

  // Main loop, once: dir is the library's folder, which exists. Reads the
  // index, drops a picture whose file is gone, and removes an upload a
  // restart broke off and, when the index read, any picture file it doesn't
  // name. An index that didn't read is kept as index.bad with every file.
  bool setup(const char *dir, SpaceFn space_fn, PngCheck png_ok);
  bool ready() const { return this->ready_; }

  // Web server task: the area's size and used bytes as kept (see above).
  // A read that failed at setup is tried again here; false, with both 0,
  // while it still fails, so a caller never takes it for a full area.
  bool space(size_t &total, size_t &used);

  // Any task. count() takes no lock: it is the number of pictures as of
  // the last change that settled (a save that failed leaves it as it was).
  int count() const { return this->listed_.load(std::memory_order_relaxed); }
  bool find(uint32_t id, ::espn::LibItem &out) const;
  // Calls f(ctx, item) for each picture in order, under the lock: f must
  // not call back into the store.
  void each(void (*f)(void *ctx, const ::espn::LibItem &it), void *ctx) const;
  // Changes with every change to the list, so a reader copies it only then.
  uint32_t version() const;

  // Main loop, every few hundred ms: find(), and the next picture to take
  // its turn between games after the one whose id is `after`, by the date
  // in `now` (lib_next_turn), that never wait. The web server task holds
  // the lock through each save of the list to flash, which held the main
  // loop up to a second during uploads on a Waveshare panel. 1 found, 0 not (or none
  // takes turns), -1 busy (the list is being changed: ask again next time).
  int try_find(uint32_t id, ::espn::LibItem &out) const;
  int try_next_turn(uint32_t after, const ::espn::LibNow &now, ::espn::LibItem &out) const;
  // The next picture with `rule` on after `after` (lib_next_with), the same
  // way. `version`, when given and not busy, gets version() without a wait
  // for the lock.
  int try_next_with(uint32_t after, uint8_t rule, ::espn::LibItem &out, uint32_t *version = nullptr) const;
  // A time of day's next step at the minute `now` (LibTime::turn), over the
  // list as it is. False when busy: t is untouched, ask again next time.
  // out is the picture for every step but NONE.
  bool try_time_turn(::espn::LibTime &t, int32_t now, bool free, ::espn::LibTime::Turn &turn,
                     ::espn::LibItem &out) const;
  // Main loop: the file of a picture try_find() or try_next_turn() gave,
  // as uploaded, into out in PSRAM, all at once. Takes no lock. False,
  // with out empty, when PSRAM has no block that big free or it couldn't
  // be read (deleted since, say). Once the file is closed, a delete that
  // hit it is finished (retry_removes).
  bool read(const ::espn::LibItem &it, ::espn::PsBytes &out);

  // Main loop: the same file read in pieces, one a loop pass, so no pass
  // holds LittleFS's lock (and the web server task's upload or delete
  // waiting on it) for a whole file. load_start() takes the item and its
  // block in PSRAM: false when PSRAM has no block that big free. Each
  // load_piece() opens the file, reads up to `most` bytes where the last
  // piece ended and closes it again, so a delete never finds it open
  // between pieces; a delete that came during a piece is finished once it
  // is closed (retry_removes). 1 when the file is in, 0 when more is to
  // come, -1 when it couldn't be read (deleted since, say): then load is
  // emptied.
  struct Load {
    ::espn::LibItem it{};  // it.id is 0 when no load is going
    ::espn::PsBytes file;
    size_t done{0};
    // file's size while the load holds its block, else 0. Written by the
    // task that runs the load (the main loop), read by the web server task
    // to count that block as free for a Show now that will replace it.
    std::atomic<size_t> held{0};
    bool active() const { return this->it.id != 0; }
    void clear();
  };
  bool load_start(const ::espn::LibItem &it, Load &load) const;
  int load_piece(Load &load, size_t most);

  // Web server task: an upload, in pieces as they arrive. begin() takes the
  // body's length; append() writes each piece straight to a file, so no
  // buffer the size of the file is ever held in internal RAM; commit()
  // checks the file and adds it under the name given: true when kept, else
  // false with what to tell the owner in err (n bytes; 128 holds any).
  void begin(size_t total);
  void append(const uint8_t *data, size_t len);
  bool commit(const char *name, uint32_t &id, char *err, size_t n);
  void abort();
  // Web server task, at a request that is no upload: an upload whose body
  // broke off (the phone left Wi-Fi part way) never reaches commit(), so
  // its file stays open and counted as used until this closes it.
  void drop_broken_upload() {
    if (this->up_fd_ >= 0)
      this->abort();
  }

  // A change to a picture's name or rules (lib_change), saved with the
  // list. When it isn't saved the picture is as it was.
  enum class Change { SAVED, NO_PICTURE, REFUSED, NOT_SAVED };
  Change change(uint32_t id, const ::espn::LibChange &c, const char **why);
  // False when there is no such picture or the list couldn't be saved.
  bool rename(uint32_t id, const char *name) {
    ::espn::LibChange c;
    c.name = name;
    const char *why = nullptr;
    return this->change(id, c, &why) == Change::SAVED;
  }
  bool remove(uint32_t id);
  // Deletes up to kLibRemoveBatch pictures with one save of the list, and
  // removes their files after letting go of the lock, so a delete of many
  // holds up the main loop's reads for one save, not one per picture.
  // Returns how many went; ids not in the list are skipped. *saved (when
  // given) is false when the list couldn't be saved: then none went.
  // A file being read can't be removed on the panel (LittleFS answers
  // EBUSY while it is open), so that one is kept and removed by
  // retry_removes(); a file that fails for any other reason waits for the
  // next start (remove_strays_).
  int remove_many(const uint32_t *ids, int n, bool *saved = nullptr);
  // Web server task, at each library request, and the main loop after a
  // read: removes the files of deleted pictures that were open when they
  // were deleted. The main loop never waits for it: with the store's lock
  // held elsewhere it leaves them for the next try.
  void retry_removes(bool wait = true);
  // Deleted pictures whose files are still waiting to go.
  int removes_left() const { return this->stuck_n_.load(std::memory_order_relaxed); }
  // Sends id's file in pieces of up to 4 KB to sink, which returns false to
  // stop. False when there is no such picture, it couldn't be read, or the
  // sink stopped.
  bool send(uint32_t id, bool (*sink)(void *ctx, const uint8_t *data, size_t len), void *ctx);

 protected:
  // Under lock_. The items whose ids are in skip (nskip of them, each
  // listed) are left out of the file; the list in RAM is not changed.
  bool save_index_(const uint32_t *skip = nullptr, int nskip = 0);
  // Setup only.
  int read_index_(const char *path, ::espn::LibItem *into, int &count, uint32_t &next_id) const;
  void drop_unread_index_();  // under lock_
  void remove_strays_();
  bool keep_stuck_(uint32_t id, uint8_t kind, size_t bytes);  // false when the slots are full
  bool id_taken_(uint32_t id) const;  // a file of either kind has this id
  void path_(uint32_t id, uint8_t kind, char *out, size_t n) const;
  bool free_(size_t &free);
  // Reads the area with space_fn and keeps the figure; false, keeping the
  // old one, when the read fails. Never under lock_.
  bool read_space_();
  // Under lock_: moves the kept used figure from a file of was bytes to one
  // of now bytes (0 for none).
  void used_moved_(size_t was, size_t now);

  bool ready_{false};
  char dir_[32]{};
  SpaceFn space_fn_{nullptr};
  PngCheck png_ok_{nullptr};

  mutable std::mutex lock_;
  ::espn::LibItem *items_{nullptr};  // kLibMax of them, in PSRAM
  int count_{0};
  std::atomic<int> listed_{0};  // count_ once settled; written under lock_, read by any task without it
  uint32_t next_id_{1};
  uint32_t version_{1};
  // The kept space figure: read by space_fn at setup (or later, when that
  // read failed), then moved by each save, delete and index save. Under
  // lock_; written at setup on the main loop before ready_, then only by the
  // web server task.
  bool space_read_{false};
  size_t total_{0}, used_{0};
  size_t index_bytes_{0};  // index.bin's size as last saved
  size_t shares_off_{0};   // metadata shares deletes took off since the last read

  int up_fd_{-1};
  size_t up_total_{0}, up_bytes_{0};
  bool up_failed_{false};
  bool up_unread_{false};  // begin() couldn't read the free space

  // Deleted pictures whose files were open for a read, under lock_.
  // One file is read at a time, so a few slots hold any real case; past
  // them a file waits for the next start (remove_strays_).
  static const int kStuckMax = 4;
  uint32_t stuck_id_[kStuckMax]{};
  size_t stuck_bytes_[kStuckMax]{};  // each picture's size, for the kept figure
  uint8_t stuck_kind_[kStuckMax]{};
  std::atomic<int> stuck_n_{0};  // written under lock_, read by any task without it
  uint8_t *send_buf_{nullptr};  // 4 KB in PSRAM, made at setup
};

#ifndef ESP_PLATFORM
// Host tests only: stands in for unlink(), so a test can answer EBUSY the
// way LittleFS does for an open file (POSIX removes an open file).
extern int (*media_unlink_hook)(const char *path);
#endif

// How a GET ?file= ended (media_http.cpp), from send()'s answer, whether
// the sink's own send to the client failed, and the bytes that went out.
enum class FileSendEnd : uint8_t {
  SENT,         // the whole file went out
  CLIENT_GONE,  // a send to the client failed: it went away, the file is fine
  UNREAD,       // the file couldn't be read before any byte went: answer 500
  UNREAD_PART,  // a read failed part way: end the reply by closing it
};

inline FileSendEnd file_send_end(bool sent_all, bool send_failed, size_t sent) {
  if (sent_all)
    return FileSendEnd::SENT;
  // A failed send can come with nothing counted as sent (the first piece),
  // so it is checked before the byte count: it is never the file's fault.
  if (send_failed)
    return FileSendEnd::CLIENT_GONE;
  return sent == 0 ? FileSendEnd::UNREAD : FileSendEnd::UNREAD_PART;
}

}  // namespace esphome::gameday
