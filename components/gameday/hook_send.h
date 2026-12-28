// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// One webhook post under one time limit. In its own header so the host test
// drives it (tests/test_hook_send.cpp).

#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <esp_http_client.h>
#include <lwip/sockets.h>

namespace espn {

// From before the listener's name is looked up to the end of its answer. As
// long as the limits it replaced allowed together: 2 s to look up a .local
// name, 3 to connect, 3 to answer.
static const uint32_t kHookLimitMs = 8000;
// Of that, for the connection alone, so a listener that is off holds the next
// event no longer than this.
static const int kHookConnectMs = 3000;

// Follows an answer byte by byte, to know when it is complete.
struct HookAnswer {
  char line[32];  // the header line being read, in lower case, cut to fit
  size_t n{0};
  bool body{false}, chunked{false};
  uint32_t length{UINT32_MAX};  // what is left of a body that gave its length
  char tail[7] = {0, 0, 0, 0, 0, '\r', '\n'};  // the last bytes of a chunked body

  // True at the answer's last byte. One that gives no length ends when the
  // listener hangs up.
  bool ends_with(char c) {
    if (this->body) {
      if (this->chunked) {
        memmove(this->tail, this->tail + 1, sizeof(this->tail) - 1);
        this->tail[sizeof(this->tail) - 1] = c;
        return memcmp(this->tail, "\r\n0\r\n\r\n", sizeof(this->tail)) == 0;
      }
      return this->length != UINT32_MAX && --this->length == 0;
    }
    if (c == '\r')
      return false;
    if (c != '\n') {
      if (this->n < sizeof(this->line) - 1)
        this->line[this->n++] = c >= 'A' && c <= 'Z' ? (char) (c + 32) : c;
      return false;
    }
    this->line[this->n] = '\0';
    this->body = this->n == 0;
    this->n = 0;
    if (strncmp(this->line, "content-length:", 15) == 0)
      this->length = (uint32_t) strtoul(this->line + 15, nullptr, 10);
    else if (strncmp(this->line, "transfer-encoding:", 18) == 0)
      this->chunked = strstr(this->line, "chunked") != nullptr;
    else if (strncmp(this->line, "http/1.", 7) == 0 && strncmp(this->line + 8, " 204", 4) == 0)
      this->length = 0;  // no body, and no need to say so
    return this->body && !this->chunked && this->length == 0;
  }
};

// Posts body and returns the answer's HTTP status, or 0 for no answer within
// `limit_ms` of `since`. `now` is millis(). The caller cleans up client, which
// closes the connection.
//
// The answer is read off the socket here: its status, 12 bytes ("HTTP/1.1
// 200"), then the rest, thrown away until it is complete, the listener hangs
// up or the limit is reached. Hanging up on a script that is still writing breaks its next
// write, and it may stop before it has done its job. ESP-IDF's client (6.1.1)
// puts its timeout on each read, so headers or a body that kept coming held
// the hook task, and every later event, for good. A webhook address is always
// http://, so the bytes on the socket are the answer's own.
//
// One wait has its own limit: lwIP's lookup of an ordinary name gives up by
// itself, after some seconds for each DNS server.
template<typename Now>
int hook_send(esp_http_client_handle_t client, const char *body, int len, uint32_t since, uint32_t limit_ms, Now now) {
  const auto left = [&]() -> int {
    const uint32_t used = now() - since;
    return used < limit_ms ? (int) (limit_ms - used) : 0;
  };
  int ms = left();
  if (ms == 0)
    return 0;
  // So a listener that keeps connections open hangs up after an answer that
  // doesn't say where it ends.
  esp_http_client_set_header(client, "Connection", "close");
  esp_http_client_set_timeout_ms(client, ms < kHookConnectMs ? ms : kHookConnectMs);
  if (esp_http_client_open(client, len) != ESP_OK || (ms = left()) == 0)
    return 0;
  esp_http_client_set_timeout_ms(client, ms);
  if (esp_http_client_write(client, body, len) != len)
    return 0;
  const int fd = esp_http_client_get_socket(client);
  // Up to `size` bytes, or 0 when the listener hung up or the time is up.
  const auto take = [&](char *out, size_t size) -> size_t {
    const int wait_ms = left();
    if (fd < 0 || wait_ms == 0)
      return 0;
    timeval wait = {};
    wait.tv_sec = wait_ms / 1000;
    wait.tv_usec = (wait_ms % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    const int n = (int) recv(fd, out, size, 0);
    return n > 0 ? (size_t) n : 0;
  };
  char line[12];
  size_t got = 0;
  while (got < sizeof(line)) {
    const size_t n = take(line + got, sizeof(line) - got);
    if (n == 0)
      return 0;
    got += n;
  }
  if (memcmp(line, "HTTP/1.", 7) != 0 || line[8] != ' ')
    return 0;
  int status = 0;
  for (int i = 9; i < 12; i++) {
    if (line[i] < '0' || line[i] > '9')
      return 0;
    status = status * 10 + (line[i] - '0');
  }
  HookAnswer answer;
  char rest[64];
  memcpy(rest, line, sizeof(line));
  for (size_t n = sizeof(line); n != 0; n = take(rest, sizeof(rest))) {
    for (size_t i = 0; i < n; i++) {
      if (answer.ends_with(rest[i]))
        return status;
    }
  }
  return status;
}

}  // namespace espn
