// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <strings.h>

namespace espn {

// The longest Host the panel answers to is a one-word name of 63 characters
// and a port. A longer one is somebody else's.
static constexpr size_t kHostMax = 80;

// Whether a request's Host header is one of the panel's own addresses. Those
// are: any IP address, any name with no dot in it (one an owner gave it in
// their router, or the panel's own without .local), and name.local. Each may
// have a port. name is the panel's, "gameday-2f6a70", and own the one its
// owner gave it (own_address.h), "" for none: "scoreboard.local".
//
// No Host at all is let through: every browser sends one.
inline bool host_is_panel(const char *host, const char *name, const char *own = "") {
  if (host == nullptr || *host == '\0')
    return true;
  size_t n;
  if (*host == '[') {  // an IPv6 address
    n = 1 + strspn(host + 1, "0123456789abcdefABCDEF:.");
    if (n < 4 || host[n] != ']')
      return false;
    n++;
  } else {
    n = strcspn(host, ":");
  }
  if (host[n] == ':') {
    const size_t digits = strspn(host + n + 1, "0123456789");
    if (digits == 0 || digits > 5 || host[n + 1 + digits] != '\0')
      return false;
  } else if (host[n] != '\0') {
    return false;
  }
  if (*host == '[')
    return true;
  if (n > 1 && host[n - 1] == '.')
    n--;  // "gameday-2f6a70.local." is the same name, written in full
  for (size_t i = 0; i < n; i++) {
    const char c = host[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
          c == '.'))
      return false;
  }
  if (n == 0 || host[0] == '.')
    return false;
  // Digits and dots are an address: no domain ends in a number.
  if (strspn(host, "0123456789.") >= n || memchr(host, '.', n) == nullptr)
    return true;
  static const char kLocal[] = ".local";
  for (const char *mine : {name, own}) {
    const size_t len = strlen(mine);
    if (len > 0 && n == len + sizeof(kLocal) - 1 && strncasecmp(host, mine, len) == 0 &&
        strncasecmp(host + len, kLocal, sizeof(kLocal) - 1) == 0)
      return true;
  }
  return false;
}

// Room for the start of a Referer: "http://", the longest Host and the
// character after it.
static constexpr size_t kRefererMax = 7 + kHostMax + 1;

// Whether a request's path, up to its '?', is path once it is decoded the way
// ESPHome's web server decodes one (url_decode in web_server_idf/utils.cpp,
// ESPHome 2026.12.3): "%XX" is that byte, '+' is a space, and a '%' without
// two hex digits after it is itself. The captive portal matches the decoded
// path, so a Save written with escapes is a Save there.
inline bool path_decodes_to(const char *uri, const char *path) {
  const auto hex = [](char c) -> int {
    if (c >= '0' && c <= '9')
      return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
  };
  if (uri == nullptr)
    return false;
  for (; *uri != '\0' && *uri != '?'; uri++, path++) {
    char c = *uri;
    if (c == '%' && hex(uri[1]) >= 0 && hex(uri[2]) >= 0) {
      c = (char) (hex(uri[1]) * 16 + hex(uri[2]));
      uri += 2;
    } else if (c == '+') {
      c = ' ';
    }
    if (*path == '\0' || c != *path)
      return false;
  }
  return *path == '\0';
}

// Whether a request was sent by a page the browser read at the address the
// request went to: its Referer starts "http://<Host>/". A form or a script on
// the panel's own page sends that. A link, an image or a redirect on another
// website's page names that website, or sends no Referer. referer may be cut
// short anywhere past kRefererMax - 1 characters.
inline bool sent_by_own_page(const char *host, const char *referer) {
  static const char kHttp[] = "http://";
  if (host == nullptr || *host == '\0' || referer == nullptr ||
      strncasecmp(referer, kHttp, sizeof(kHttp) - 1) != 0)
    return false;
  const char *from = referer + sizeof(kHttp) - 1;
  const size_t n = strlen(host);
  return strncasecmp(from, host, n) == 0 && (from[n] == '/' || from[n] == '\0');
}

}  // namespace espn
