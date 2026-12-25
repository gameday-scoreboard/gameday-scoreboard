// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A celebration played on request (/gameday/set celebnow): the setup's last
// screen, or the device page's Try it, shows the owner what a score looks
// like. When the panel says no, and what it plays. Pure, no ESPHome
// includes: the host tests and tests/web/mock_device.py check the same rules
// (tests/fixtures/set_cases.json).
#pragma once
#include <cstdint>
#include <string>

#include "celeb_plan.h"
#include "leagues.h"

namespace espn {

// Why the panel won't play one now, NONE when it will. In this order: the
// owner turned Celebrations off, the screen is dark (Power off or the night
// schedule's screen-off), a game is live on the board (a real score could
// come any second, and the owner is watching it), or another page is up
// (Clock, Effects, a Smart board, Flights, Weather, or F1, Golf, UFC or two
// or four games in the board's place), where the splash wouldn't be seen.
// board_up is board_page_up() (sport_turn.h).
enum class CelebNowBlock : uint8_t { NONE = 0, OFF, DARK, LIVE, PAGE };

inline CelebNowBlock celeb_now_block(CelebLevel level, bool dark, bool live, bool board_up) {
  if (level == CelebLevel::OFF)
    return CelebNowBlock::OFF;
  if (dark)
    return CelebNowBlock::DARK;
  if (live)
    return CelebNowBlock::LIVE;
  if (!board_up)
    return CelebNowBlock::PAGE;
  return CelebNowBlock::NONE;
}

// The refusal's "why", for an app to act on.
inline const char *celeb_now_why(CelebNowBlock b) {
  switch (b) {
    case CelebNowBlock::OFF:
      return "off";
    case CelebNowBlock::DARK:
      return "dark";
    case CelebNowBlock::LIVE:
      return "live";
    case CelebNowBlock::PAGE:
      return "page";
    default:
      return "";
  }
}

// The refusal's "error", in words an owner can be shown as they are.
inline const char *celeb_now_words(CelebNowBlock b) {
  switch (b) {
    case CelebNowBlock::OFF:
      return "Celebrations are set to Off.";
    case CelebNowBlock::DARK:
      return "The panel's screen is off.";
    case CelebNowBlock::LIVE:
      return "A game is live on the board.";
    case CelebNowBlock::PAGE:
      return "Another page is up. Celebrations play on the Scoreboard.";
    default:
      return "";
  }
}

// The panel's own gold (gameday_card.h kGamedayCardAccent), for a
// celebration with no team.
constexpr uint32_t kCelebNowPanelRgb = 0xF5B301;
constexpr uint32_t kCelebNowPanelMs = 5000;

// What plays: the score show of the team's sport in its color, the way the
// owner's own team's score looks (celebrate.h), or a flash of the same words
// on Subtle. With no team (has_team false) the words are GAME DAY! over
// confetti in the panel's gold. rgb is the team's color as the panel last
// read it, 0 when it hasn't read one (a team it doesn't follow yet), which
// takes the panel's gold too.
inline CelebPlan celeb_now_plan(CelebLevel level, bool has_team, Sport sport, uint32_t rgb) {
  CelebPlan p;
  if (level == CelebLevel::OFF)
    return p;
  p.color = celeb_bright(has_team && rgb != 0 ? rgb : kCelebNowPanelRgb);
  p.alt = celeb_alt_for(p.color);
  if (!has_team) {
    p.kind = CelebKind::WIN;
    p.text = "GAME DAY!";
    p.duration_ms = kCelebNowPanelMs;
  } else {
    switch (sport) {
      case Sport::FOOTBALL:
        p.kind = CelebKind::TOUCHDOWN;
        p.text = "TOUCHDOWN!";
        p.duration_ms = kCelebTouchdownMs;
        break;
      case Sport::BASEBALL:
        p.kind = CelebKind::HOME_RUN;
        p.text = "HOME RUN!";
        p.duration_ms = kCelebHomeRunMs;
        break;
      case Sport::BASKETBALL:
        p.kind = CelebKind::THREE;
        p.text = "THREE!";
        p.duration_ms = kCelebThreeMs;
        break;
      case Sport::HOCKEY:
        p.kind = CelebKind::GOAL_LAMP;
        p.text = "GOAL!";
        p.duration_ms = kCelebGoalMs;
        break;
      case Sport::SOCCER:
        p.kind = CelebKind::GOAL_NET;
        p.text = "GOAL!";
        p.duration_ms = kCelebGoalMs;
        break;
#if SPORT_LACROSSE()
      case Sport::LACROSSE:
        p.kind = CelebKind::LAX_GOAL;
        p.text = "GOAL!";
        p.duration_ms = kCelebLaxGoalMs;
        break;
#endif
      case Sport::VOLLEYBALL:
      default:
        p.kind = CelebKind::WAVE;
        p.text = "SET!";
        p.duration_ms = kCelebWaveMs;
        break;
    }
  }
  if (level == CelebLevel::SUBTLE) {
    p.kind = CelebKind::FLASH;
    p.duration_ms = kCelebFlashMs;
  }
  return p;
}

}  // namespace espn
