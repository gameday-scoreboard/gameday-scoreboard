// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What GET /gameday/screen answers when it has no picture to send. The copy
// of the screen (screen_mirror.h) fills only while LVGL draws, so while
// nothing is drawn it holds the last lit picture: the answer says why in
// place of that picture, and the device page and the apps show it.
#pragma once

namespace espn {

// The dark guard's rule (gd_dark_check in pages/guard.yaml): LVGL pauses
// while the screen is dark (screen_dark()), unless the night rule is lifted
// (QC, the FCC screen, a held button, setup after "Reset Wi-Fi": they draw on
// a dark panel) or an effect has the screen (it pauses LVGL itself).
inline bool screen_paused_dark(bool screen_dark, bool night_rule_on, bool fx_on) {
  return screen_dark && night_rule_on && !fx_on;
}

// The JSON answer in place of a picture, or nullptr when the copy is live.
// Dark first: a dark screen shows nothing, whatever page is up.
inline const char *screen_no_picture(bool paused_dark, bool effects_up) {
  if (paused_dark)
    return "{\"drawn\":\"dark\"}";
  if (effects_up)
    return "{\"drawn\":\"effects\"}";
  return nullptr;
}

}  // namespace espn
