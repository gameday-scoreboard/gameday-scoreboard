// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Which leagues a build has: 1 is on, 0 is off. An off league stays in the
// source and takes no bytes: no row, no teams, nothing on the device page.
// scripts/switch_leagues.py changes one and rebuilds the files that follow.
//
// Code outside the tables asks with `#if LEAGUE_NASCAR()`, and app.js with
// `// #if NASCAR` to `// #endif`. They are written as functions so that a
// name with no line here stops the compile instead of reading as off.
#pragma once

#define LEAGUE_NFL() 1
#define LEAGUE_NCAA() 1
#define LEAGUE_MLB() 1
#define LEAGUE_MLS() 1
#define LEAGUE_EPL() 1
#define LEAGUE_NWSL() 1
#define LEAGUE_NBA() 1
#define LEAGUE_WNBA() 1
#define LEAGUE_MCBB() 1
#define LEAGUE_WCBB() 1
#define LEAGUE_NHL() 1
#define LEAGUE_WCVB() 1
#define LEAGUE_MCHK() 1
#define LEAGUE_PGA() 1
#define LEAGUE_LPGA() 1
#define LEAGUE_EUR() 1

#define LEAGUE_LALIGA() 0
#define LEAGUE_BUNDESLIGA() 0
#define LEAGUE_SERIEA() 0
#define LEAGUE_LIGUE1() 0
#define LEAGUE_LIGAMX() 0
#define LEAGUE_UCL() 0
#define LEAGUE_UEL() 0
#define LEAGUE_EFLC() 0
#define LEAGUE_WSL() 0
#define LEAGUE_PWHL() 0
#define LEAGUE_WCHK() 0
#define LEAGUE_CBASE() 0
#define LEAGUE_CSOFT() 0
#define LEAGUE_UFL() 0
#define LEAGUE_GLEAGUE() 0
#define LEAGUE_MCVB() 0
#define LEAGUE_PLL() 0
#define LEAGUE_NLL() 0
#define LEAGUE_MCLAX() 0
#define LEAGUE_WCLAX() 0

// Read on their own, as Formula 1 (racing.h) and the UFC (ufc.h) are, so they
// have no League value and no kLeagues row.
#define LEAGUE_NASCAR() 0
#define LEAGUE_INDYCAR() 0
#define LEAGUE_PFL() 0
