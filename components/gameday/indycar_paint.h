// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The colors each IndyCar wore most in the 2026 season, read by eye from the
// series' spotter guides and openwheel.com's list of the year's liveries: its
// sidepods and engine cover, its wings and nose, and its number. Several cars
// change sponsors every few races, and drivers change teams between seasons,
// so go over the list each February.
#pragma once

#include "race_art.h"

#if LEAGUE_INDYCAR()

namespace espn {

inline constexpr PaintRow kIndycarPaint[] = {
    {2, 0xC8142D, 0xFFFFFF, 0xFFFFFF},  // Josef Newgarden
    {3, 0xFFFFFF, 0xE6141E, 0xE6141E},  // Scott McLaughlin
    {4, 0xFFFFFF, 0x00A046, 0x00A046},  // Caio Collet
    {5, 0x18181C, 0xFF7D00, 0xFFFFFF},  // Pato O'Ward
    {6, 0x1496DC, 0xFF7D00, 0xFFFFFF},  // Nolan Siegel
    {7, 0xFF7D00, 0x18181C, 0x18181C},  // Christian Lundgaard
    {8, 0x0F3CB4, 0xFFD200, 0xFFD200},  // Kyffin Simpson
    {9, 0xFF6E1E, 0x0A4BB4, 0x0A4BB4},  // Scott Dixon
    {10, 0xFFCD00, 0xD7141E, 0x18181C},  // Alex Palou
    {11, 0x8291AA, 0xD21E82, 0xFFFFFF},  // Katherine Legge
    {12, 0xFF322D, 0xE6FF32, 0xE6FF32},  // David Malukas
    {14, 0x142D96, 0xE6322D, 0xFFFFFF},  // Santino Ferrucci
    {15, 0xFFFFFF, 0x1E96D2, 0x1446B4},  // Graham Rahal
    {18, 0x18181C, 0xF08728, 0xFFFFFF},  // Romain Grosjean
    {19, 0x18181C, 0xFFFFFF, 0xFFFFFF},  // Dennis Hauger
    {20, 0xB4DCE6, 0xFFDC1E, 0x18181C},  // Alexander Rossi
    {21, 0xFFD700, 0x18181C, 0x1E3C78},  // Christian Rasmussen
    {23, 0x0A3296, 0xFFFFFF, 0xFFFFFF},  // Conor Daly
    {24, 0x18181C, 0x14E628, 0xFFFFFF},  // Jack Harvey
    {26, 0xE1F01E, 0x18181C, 0x18181C},  // Will Power
    {27, 0x1482F0, 0x18181C, 0xFFFFFF},  // Kyle Kirkwood
    {28, 0x1EC8A5, 0x18181C, 0xFFFFFF},  // Marcus Ericsson
    {31, 0xFFFFFF, 0x6432C8, 0xFF7814},  // Ryan Hunter-Reay
    {33, 0xE61428, 0xC8E6E6, 0x18181C},  // Ed Carpenter
    {45, 0x18181C, 0xFFFFFF, 0x46DC28},  // Louis Foster
    {47, 0x18181C, 0xE6282D, 0xF5F50A},  // Mick Schumacher
    {51, 0xFFFFFF, 0xF0461E, 0xDC1428},  // Jacob Abel
    {60, 0x18181C, 0x1E96C8, 0xE14632},  // Felix Rosenqvist
    {66, 0xBE1428, 0xFFFFFF, 0xFFFFFF},  // Marcus Armstrong
    {75, 0x18181C, 0xDC1E32, 0xFFFFFF},  // Takuma Sato
    {76, 0x0A46C8, 0xFFFFFF, 0xFFFFFF},  // Rinus VeeKay
    {77, 0xE6281E, 0x1E3296, 0xF0E6D2},  // Sting Ray Robb
    {106, 0x50A028, 0x1E64B4, 0xFFFFFF},  // Helio Castroneves (the 06)
};

}  // namespace espn

#endif  // LEAGUE_INDYCAR()
