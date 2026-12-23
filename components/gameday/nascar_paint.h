// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The colors each NASCAR Cup car wore most in the 2026 season, read by eye
// from race pictures: its body, its trim and its number. Cars change sponsors
// through a season, and numbers change hands between seasons, so go over the
// list each February.
#pragma once

#include "racing_page.h"

#if LEAGUE_NASCAR()

namespace espn {

struct CarPaint {
  uint32_t body, trim, ink;
};

struct NascarPaint {
  uint8_t num;
  uint16_t body, trim, ink;  // as the panel's pixels, to keep the list small
  constexpr NascarPaint(uint8_t n, uint32_t b, uint32_t t, uint32_t i)
      : num(n), body(f1_565(b)), trim(f1_565(t)), ink(f1_565(i)) {}
};

inline constexpr NascarPaint kNascarPaint[] = {
    {1, 0xFFFFFF, 0x5AB4FF, 0x0F2896},  // Ross Chastain
    {2, 0xD7FF00, 0x0A2378, 0x18181C},  // Austin Cindric
    {3, 0xE61423, 0x18181C, 0xFFFFFF},  // Austin Dillon
    {4, 0x18181C, 0xFFAF00, 0xFFFFFF},  // Noah Gragson
    {5, 0x0050DC, 0xFFFFFF, 0xFFFFFF},  // Kyle Larson
    {6, 0x18181C, 0x00CDAF, 0x00CDAF},  // Brad Keselowski
    {7, 0x1446EB, 0x50D71E, 0x5AE11E},  // Daniel Suarez
    {8, 0x3CDC28, 0x1432AA, 0xFFFFFF},  // Kyle Busch
    {9, 0xFFFFFF, 0x0041D7, 0x0A1E78},  // Chase Elliott
    {10, 0x18181C, 0xE61423, 0xE61423},  // Ty Dillon
    {11, 0xFFFFFF, 0x0F1E78, 0xDC0F28},  // Denny Hamlin
    {12, 0xD7FF00, 0x18181C, 0x18181C},  // Ryan Blaney
    {16, 0x18181C, 0x28DC32, 0x28DC32},  // AJ Allmendinger
    {17, 0x18181C, 0xFF8200, 0xFF8200},  // Chris Buescher
    {19, 0xFF4B0A, 0x4B4E58, 0xFFFFFF},  // Chase Briscoe
    {20, 0x18181C, 0xFFFFFF, 0xFFFFFF},  // Christopher Bell
    {21, 0xFFFFFF, 0xE61423, 0xC89128},  // Josh Berry
    {22, 0xFFCD00, 0xE61419, 0xE61419},  // Joey Logano
    {23, 0x551EBE, 0xA582FF, 0xFFFFFF},  // Bubba Wallace
    {24, 0xE61423, 0x143CC8, 0xD7FF00},  // William Byron
    {33, 0x0F1E69, 0xD75F19, 0xFFFFFF},  // Austin Hill
    {34, 0xFFD200, 0xEB2D14, 0x18181C},  // Todd Gilliland
    {35, 0x18181C, 0x5AE61E, 0xFFFFFF},  // Riley Herbst
    {38, 0x0F4BD7, 0x78DC28, 0xFFFFFF},  // Zane Smith
    {41, 0xE61423, 0x96A0AF, 0xFFFFFF},  // Cole Custer
    {42, 0xFFFFFF, 0x0F2D82, 0x00468C},  // John Hunter Nemechek
    {43, 0x00963C, 0xFFFFFF, 0xFFFFFF},  // Erik Jones
    {45, 0x18181C, 0xE1193C, 0xFFFFFF},  // Tyler Reddick
    {47, 0x18181C, 0xD71423, 0xFFFFFF},  // Ricky Stenhouse Jr.
    {48, 0x6E1EC8, 0xD7FF00, 0xFFFFFF},  // Alex Bowman
    {51, 0x1441C8, 0x46C3EB, 0xFFFFFF},  // Cody Ware
    {54, 0x18181C, 0x5AE61E, 0xFFFFFF},  // Ty Gibbs
    {60, 0x18181C, 0x00CDAF, 0x00CDAF},  // Ryan Preece
    {62, 0xFFFFFF, 0x1E5AC8, 0x18181C},  // Casey Mears, Anthony Alfredo
    {66, 0xFFFFFF, 0x18181C, 0x18181C},  // Chad Finchum, Josh Bilicki, others
    {67, 0xD7FF00, 0x18181C, 0x18181C},  // Corey Heim
    {71, 0x142D87, 0x28D7B9, 0xFFFFFF},  // Michael McDowell
    {77, 0x0F55E6, 0xFFFFFF, 0xFFFFFF},  // Carson Hocevar
    {84, 0x0082F5, 0xFFC800, 0x141E50},  // Jimmie Johnson
    {88, 0x0C195F, 0xFFB900, 0xFFFFFF},  // Connor Zilisch
    {97, 0x18181C, 0xAAEB1E, 0xFFFFFF},  // Shane van Gisbergen
};

}  // namespace espn

#endif  // LEAGUE_NASCAR()
