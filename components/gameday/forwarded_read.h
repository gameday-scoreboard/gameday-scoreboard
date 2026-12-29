// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// A read on a kept ESPN connection (EspnConn in gameday.cpp) that ESPN
// answers with a new address. In its own header so the host test drives it
// (tests/test_forwarded_read.cpp).

namespace espn {

// The statuses http_request follows (its is_redirect()). Not 304 or 300,
// which name no new address.
inline bool is_forward(int status) {
  return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

// Whether `reply` is a forward to follow. If so it and its connection are let
// go of here, and the caller reads the same address through http_request,
// which goes where it points. Any other reply is left as it is.
//
// `vouched`: false for a server the panel couldn't verify and reads anyway
// (cert_trust.h). A sign-in network can sit in ESPN's place there, and its
// login page, a 200, would count as ESPN answering and take the sign-in
// screen down. Its forward stays a failed read.
// `time_up`: the job has no time left for another read.
//
// The reply ends before `close` frees the client it reads from, and both
// before the next read opens its own, so two are never open at once.
template<typename ReplyPtr, typename Close>
bool leave_for_forward(ReplyPtr &reply, bool vouched, bool time_up, Close close) {
  if (reply == nullptr || !is_forward(reply->status_code) || !vouched || time_up)
    return false;
  reply->end();
  reply = nullptr;
  close();
  return true;
}

}  // namespace espn
