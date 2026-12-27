// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What every JSON parser of the firmware reads from. ArduinoJson's parser is a
// template over its reader, so each reader type is one more copy of it in
// flash: all of them read through this one.
#pragma once

#include <cstddef>
#include <cstring>

namespace espn {

// A body handed out a block at a time. read() stays inline and only a new
// block is a virtual call, so a document of 750 KB costs 750 of them.
class ByteSource {
 public:
  ByteSource() = default;
  ByteSource(const ByteSource &) = delete;
  ByteSource &operator=(const ByteSource &) = delete;

  int read() {
    if (this->pos_ == this->len_ && !this->fill_())
      return -1;
    return (unsigned char) this->buf_[this->pos_++];
  }

  size_t readBytes(char *dst, size_t n) {
    size_t copied = 0;
    while (copied < n && (this->pos_ < this->len_ || this->fill_())) {
      const size_t left = this->len_ - this->pos_;
      const size_t take = n - copied < left ? n - copied : left;
      memcpy(dst + copied, this->buf_ + this->pos_, take);
      this->pos_ += take;
      copied += take;
    }
    return copied;
  }

 protected:
  ~ByteSource() = default;
  // The body's next bytes into buf, at most n: how many, 0 at its end. Not
  // called again after a 0.
  virtual size_t next_block(char *buf, size_t n) = 0;

 private:
  bool fill_() {
    if (this->eof_)
      return false;
    this->pos_ = 0;
    this->len_ = this->next_block(this->buf_, sizeof(this->buf_));
    this->eof_ = this->len_ == 0;
    return !this->eof_;
  }

  size_t pos_{0};
  size_t len_{0};
  bool eof_{false};
  char buf_[1024];
};

}  // namespace espn
