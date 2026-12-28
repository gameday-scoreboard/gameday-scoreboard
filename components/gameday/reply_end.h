// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The end of one reply on a connection kept for the next read (EspnConn in
// gameday.cpp). In its own header so the host test drives it
// (tests/test_reply_end.cpp).

#include <esp_http_client.h>

namespace espn {

// Lets go of a reply. `complete`: its whole body came in. Returns whether
// the connection is still open for the next read.
//
// ESP-IDF's client (5.5.6, 6.1.1) keeps the body bytes that came with the
// headers until they are read, through a close too, and the next reply's
// body starts with them: a read stopped early made the next ones fail. So
// they are dropped here, whether none or some of them were read.
inline bool end_reply(esp_http_client_handle_t client, bool complete) {
  esp_http_client_clear_response_buffer(client);
  if (complete && esp_http_client_is_persistent_connection(client))
    return true;
  esp_http_client_close(client);
  return false;
}

}  // namespace espn
