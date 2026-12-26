# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""leagues.h's kLeagues table and league_switches.h, read once for every Python
file that needs them: the scripts and tests/web/mock_device.py. No ESPHome
imports, so the scripts load it by path.

A row or a switch the patterns can't read stops the caller instead of dropping
the league.
"""

from pathlib import Path
import re

LEAGUES_H = Path(__file__).resolve().parent / "leagues.h"
SWITCHES_H = Path(__file__).resolve().parent / "league_switches.h"

SWITCH_RE = re.compile(r"^#define LEAGUE_(\w+)\(\) ([01])$", re.M)
# An `#if LEAGUE_X()` with nothing nested in it, its #else if it has one.
_IF_RE = re.compile(r"^#if LEAGUE_(\w+)\(\)\n((?:(?!#).*\n)*)(?:#else\n((?:(?!#).*\n)*))?#endif.*\n", re.M)
# LeagueInfo's fields, in order.
_ROW_RE = re.compile(
    r'LEAGUE_ROW\((\w+),\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)",\s*Sport::(\w+),'
    r'\s*(true|false),\s*(true|false),\s*(\d+)(?:,\s*"([^"]*)")?\)'
)


def switches(text=None):
    """{"NFL": True, ...} for every line in league_switches.h."""
    if text is None:
        text = SWITCHES_H.read_text(encoding="utf-8")
    found = SWITCH_RE.findall(text)
    if not found or len(found) != text.count("#define ") or len(dict(found)) != len(found):
        raise ValueError("league_switches.h: every line is `#define LEAGUE_<NAME>() 0` or `1`, one per league")
    return {name: value == "1" for name, value in found}


def without_off(text, on=None):
    """A header's text without what it has inside `#if LEAGUE_X()` for a league that is off."""
    on = switches() if on is None else on
    return _IF_RE.sub(lambda m: m[2] if on[m[1]] else m[3] or "", text)


def leagues(text=None, off=False):
    """kLeagues rows in order, each a dict: league (the enum name), key, path,
    prefix, logo_dir, sport, season_list, logo_by_id, linger_min, live_name, on.
    Only the leagues switched on, or every row with off=True."""
    if text is None:
        text = LEAGUES_H.read_text(encoding="utf-8")
    start = text.find("kLeagues[] = {")
    end = text.find("\n};", start)
    if start < 0 or end < 0:
        raise ValueError("leagues.h has no kLeagues table")
    body = "\n".join(ln for ln in text[start:end].splitlines() if not ln.lstrip().startswith("//"))
    on = switches()
    rows = []
    for m in _ROW_RE.finditer(body):
        lg, key, path, prefix, logo_dir, sport, season_list, by_id, linger, live_name = m.groups()
        if lg not in on:
            raise ValueError(f"leagues.h: {lg} has no line in league_switches.h")
        rows.append(
            {
                "league": lg,
                "key": key,
                "path": path,
                "prefix": prefix,
                "logo_dir": logo_dir,
                "sport": sport,
                "season_list": season_list == "true",
                "logo_by_id": by_id == "true",
                "linger_min": int(linger),
                "live_name": live_name or prefix,
                "on": on[lg],
            }
        )
    if not rows or len(rows) != body.count("LEAGUE_ROW("):
        raise ValueError(f"leagues.h: read {len(rows)} of {body.count('LEAGUE_ROW(')} kLeagues rows; check the field order")
    return [r for r in rows if off or r["on"]]
