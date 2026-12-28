// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The panel's recent warnings and errors, kept in a fixed buffer so a problem
// report (GET /gameday/report) can include them. keep() says which lines.
//
// Each line is the uptime in seconds, a space, and the logger's console line
// with its color codes taken out: "5123 [W][gameday:4088]: Request failed".
// When the buffer is full the oldest bytes are written over; copy() starts
// at the first whole line. Nothing here allocates: the buffer is handed in
// once by attach(). Pure, with no ESPHome includes, so the host tests build
// it (tests/test_report.cpp). Not thread safe: the caller guards it
// (CrashReport's ring_mutex_).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace log_ring {

// A longer line is cut here, the uptime included.
static constexpr size_t MAX_LINE = 200;

// ESPHome's log levels (esphome/core/log.h): 1 error, 2 warning, 3 info.
static constexpr uint8_t LEVEL_WARN = 2;

// Which lines the ring keeps: warnings and errors (level 1 and 2) from these
// components only. An allow list, not a scrubber: info lines name the
// weather town and its coordinates, the banner text and more, and a line a
// new component adds stays out until it is named here. The problem report
// still scrubs what it sends (gameday/report.h), since a warning can carry
// a network name, an address or a link.
inline bool keep(uint8_t level, const char *tag) {
  static const char *const TAGS[] = {
      "gameday",      "gameday.logo",        "gameday.picture",  "crash_report", "esp32.crash",
      "saved_networks", "panel_layout",      "wifi",             "http_request", "http_request.idf",
      "http_request.update", "http_request.ota", "esphome.ota",   "ota",          "safe_mode",
      "app",          "component",           "api",              "api.connection",
      "storage",      "gameday.media",       "gameday.library",
      // Why a join failed: ESPHome's ESP-IDF Wi-Fi code logs "Disconnected ssid=... reason='4-Way Handshake
      // Timeout'" (a wrong password) under a tag of its own, and setup over Bluetooth says why it refused one.
      "wifi_esp32",   "improv_ble.component",
  };
  if (level == 0 || level > LEVEL_WARN || tag == nullptr)
    return false;
  for (const char *t : TAGS)
    if (strcmp(tag, t) == 0)
      return true;
  return false;
}

class LogRing {
 public:
  // buf holds size bytes for as long as the ring is used.
  void attach(char *buf, size_t size) {
    this->buf_ = size >= 2 ? buf : nullptr;
    this->size_ = size >= 2 ? size : 0;
    this->head_ = 0;
    this->wrapped_ = false;
  }
  bool ready() const { return this->buf_ != nullptr; }
  size_t size() const { return this->size_; }
  // Bytes ever added. Comes round to 0 after 4 GB, so only differences count.
  uint32_t written() const { return this->written_; }

  // Adds one line as the logger hands it over: ANSI color sequences are
  // dropped, and so are a carriage return and the newline at its end.
  void add(uint32_t uptime_s, const char *msg, size_t len) {
    if (this->buf_ == nullptr || msg == nullptr)
      return;
    char line[MAX_LINE];
    int p = snprintf(line, sizeof(line), "%u ", (unsigned) uptime_s);
    size_t n = p > 0 ? (size_t) p : 0;
    // The ring keeps one byte for the newline, and a line never covers itself.
    size_t room = sizeof(line) - 1;
    if (room > this->size_ - 1)
      room = this->size_ - 1;
    for (size_t i = 0; i < len && n < room; i++) {
      const char c = msg[i];
      if (c == '\033') {
        // ESC [ parameters, then one final byte from @ to ~.
        i++;
        if (i < len && msg[i] == '[') {
          while (i + 1 < len && !(msg[i + 1] >= '@' && msg[i + 1] <= '~'))
            i++;
          i++;
        }
        continue;
      }
      if (c == '\r' || c == '\0')
        continue;
      line[n++] = c;
    }
    while (n > 0 && line[n - 1] == '\n')
      n--;
    if (n > room)
      n = room;
    for (size_t i = 0; i < n; i++)
      this->put_(line[i]);
    this->put_('\n');
  }

  // Copies the newest whole lines, oldest first, into out, at most cap bytes.
  // Returns the bytes written, 0 when no whole line fits. No terminating NUL.
  size_t copy(char *out, size_t cap) const {
    if (this->buf_ == nullptr || out == nullptr || cap == 0)
      return 0;
    const size_t total = this->wrapped_ ? this->size_ : this->head_;
    const size_t take = total < cap ? total : cap;
    const size_t start = this->wrapped_ ? this->head_ : 0;
    size_t from = (start + (total - take)) % this->size_;
    size_t first = this->size_ - from;
    if (first > take)
      first = take;
    memcpy(out, this->buf_ + from, first);
    memcpy(out + first, this->buf_, take - first);
    // Only the start of a buffer that was never written over, copied whole,
    // is known to be the start of a line.
    if (!this->wrapped_ && take == total)
      return take;
    const void *nl = memchr(out, '\n', take);
    if (nl == nullptr)
      return 0;
    const size_t skip = (size_t) (static_cast<const char *>(nl) - out) + 1;
    memmove(out, out + skip, take - skip);
    return take - skip;
  }

 private:
  void put_(char c) {
    this->buf_[this->head_++] = c;
    this->written_++;
    if (this->head_ == this->size_) {
      this->head_ = 0;
      this->wrapped_ = true;
    }
  }

  char *buf_{nullptr};
  size_t size_{0};
  size_t head_{0};  // where the next byte goes
  bool wrapped_{false};
  uint32_t written_{0};
};

// ESPHome logs why a join failed again on every try, about every 30 seconds
// for each saved network, which would leave an hour's outage little else in
// the ring. So a wifi_esp32 line the ring already has is skipped: the same
// line is kept again after AGAIN_S, or sooner once half the ring has been
// written since. Off Wi-Fi the failed downloads can fill the ring in three
// minutes, and the reason must still be in it. Same guard as the ring.
class Repeats {
 public:
  static constexpr uint32_t AGAIN_S = 600;

  // True when the ring has this line already, so it needn't go in.
  bool skip(const LogRing &ring, uint32_t uptime_s, const char *tag, const char *msg, size_t len) {
    if (tag == nullptr || msg == nullptr || strcmp(tag, "wifi_esp32") != 0)
      return false;
    uint32_t hash = 2166136261u;  // FNV-1a
    for (size_t i = 0; i < len; i++)
      hash = (hash ^ (uint8_t) msg[i]) * 16777619u;
    hash |= 1;  // 0 is an empty place
    const Seen now{hash, uptime_s, ring.written()};
    for (Seen &s : this->seen_) {
      if (s.hash != hash)
        continue;
      if (uptime_s - s.at_s < AGAIN_S && now.at_byte - s.at_byte < ring.size() / 2)
        return true;
      s = now;
      return false;
    }
    this->seen_[this->next_] = now;
    this->next_ = (uint8_t) ((this->next_ + 1) % SEEN);
    return false;
  }

 private:
  // Up to five saved networks, some with two reasons in turn
  static constexpr size_t SEEN = 8;
  struct Seen {
    uint32_t hash;
    uint32_t at_s;
    uint32_t at_byte;
  };
  Seen seen_[SEEN]{};
  uint8_t next_{0};
};

}  // namespace log_ring
