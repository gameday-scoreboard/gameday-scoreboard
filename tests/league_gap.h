// A gap in the League numbers, for test_league_gap.cpp: men's college hockey
// (14) off and the NWSL (15) on, whatever league_switches.h ships. The compiler
// takes this file first (-include) in every source of the program, and
// league_switches.h is read once, so its own lines don't put hockey back.
#pragma once

#include "league_switches.h"

#undef LEAGUE_MCHK
#define LEAGUE_MCHK() 0
#undef LEAGUE_NWSL
#define LEAGUE_NWSL() 1
