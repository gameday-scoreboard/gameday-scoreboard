// A stand-in for ESP-IDF's HTTP client: the calls a webhook post makes. The
// connection is a real socket, whose other end the test writes the answer to.
#pragma once

#include <string>

typedef int esp_err_t;
constexpr esp_err_t ESP_OK = 0, ESP_FAIL = -1;

struct FakeHttp {
  bool connects{true};
  int takes{1 << 20};  // how much of the body the connection takes before it drops
  int fd{-1};
  void (*connecting)(){nullptr};  // runs while it connects

  std::string sent;
  int length{-1};   // the Content-Length asked for
  int timeout{0};  // the last timeout set
  int connect_timeout{0};  // the one it connected under
  std::string headers;
};
typedef FakeHttp *esp_http_client_handle_t;

inline esp_err_t esp_http_client_set_timeout_ms(esp_http_client_handle_t c, int ms) {
  c->timeout = ms;
  return ESP_OK;
}
inline esp_err_t esp_http_client_set_header(esp_http_client_handle_t c, const char *key, const char *value) {
  c->headers += std::string(key) + ": " + value + "\n";
  return ESP_OK;
}
inline esp_err_t esp_http_client_open(esp_http_client_handle_t c, int write_len) {
  c->length = write_len;
  c->connect_timeout = c->timeout;
  if (c->connecting != nullptr)
    c->connecting();
  return c->connects ? ESP_OK : ESP_FAIL;
}
inline int esp_http_client_write(esp_http_client_handle_t c, const char *data, int len) {
  if (len > c->takes)
    return -1;
  c->sent.append(data, (size_t) len);
  return len;
}
inline int esp_http_client_get_socket(esp_http_client_handle_t c) { return c->fd; }
