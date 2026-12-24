// A stand-in for ESP-IDF's HTTP client: replies the test writes, on one
// client kept across them. It keeps the body bytes that come with the
// headers the way esp_http_client.c does (http_on_body, esp_http_client_read
// and esp_http_client_cached_buf_cleanup, the same in 5.5.6 and 6.1.1).
#pragma once

#include <algorithm>
#include <deque>
#include <string>

typedef int esp_err_t;
constexpr esp_err_t ESP_OK = 0, ESP_FAIL = -1;

struct FakeReply {
  std::string with_headers;  // the body bytes in the same read as the headers
  std::string later;         // the rest, still on the connection
  bool keep_alive{true};
};

struct FakeHttp {
  std::deque<FakeReply> replies;
  int connects{0};
  // Times ESP-IDF's assert(orig_raw_data == raw_data) was false. The
  // firmware is built with NDEBUG, which leaves that assert out.
  int asserts{0};

  bool open{false}, keep_alive{true};
  std::string wire;   // body bytes still to come on the open connection
  std::string block;  // orig_raw_data
  size_t at{0};       // raw_data - orig_raw_data: how much of it was read
  size_t held{0};     // raw_len
};
typedef FakeHttp *esp_http_client_handle_t;

inline esp_err_t esp_http_client_open(esp_http_client_handle_t c, int) {
  if (!c->open)
    c->connects++;
  c->open = true;
  return ESP_OK;
}
inline long long esp_http_client_fetch_headers(esp_http_client_handle_t c) {
  if (!c->wire.empty() || c->replies.empty())
    return ESP_FAIL;  // the rest of an old body where the headers should be
  const FakeReply reply = c->replies.front();
  c->replies.pop_front();
  c->keep_alive = reply.keep_alive;
  c->wire = reply.later;
  if (!reply.with_headers.empty()) {
    if (c->at != 0)
      c->asserts++;
    // realloc to held + new, then the new bytes at held: what is kept is
    // the block's start, not the bytes nobody has read.
    c->block.resize(c->held);
    c->block += reply.with_headers;
    c->held = c->block.size();
    c->at = 0;
  }
  return (long long) (reply.with_headers.size() + reply.later.size());
}
inline esp_err_t esp_http_client_clear_response_buffer(esp_http_client_handle_t c) {
  c->block.clear();
  c->at = c->held = 0;
  return ESP_OK;
}
inline int esp_http_client_read(esp_http_client_handle_t c, char *buf, int len) {
  size_t n = std::min(c->held, (size_t) len);
  c->block.copy(buf, n, c->at);
  c->at += n;
  c->held -= n;
  if (c->held == 0)
    esp_http_client_clear_response_buffer(c);
  const size_t more = std::min(c->wire.size(), (size_t) len - n);
  c->wire.copy(buf + n, more);
  c->wire.erase(0, more);
  return (int) (n + more);
}
inline bool esp_http_client_is_persistent_connection(esp_http_client_handle_t c) { return c->keep_alive; }
inline esp_err_t esp_http_client_close(esp_http_client_handle_t c) {
  c->open = false;
  c->wire.clear();
  return ESP_OK;
}
