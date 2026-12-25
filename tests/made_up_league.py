"""Copies the firmware's headers into build/league40/ with a
made-up league at League value 40, for test_many_leagues.cpp, and one at 36
that league_switches.h has off: the rows are the NWSL's under other names, so
they keep up with kLeagues' columns.

  python3 made_up_league.py <out folder>
"""

import re
import shutil
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent / "components"


def main():
    out = Path(sys.argv[1])
    for d in ("gameday", "panel_layout"):
        (out / d).mkdir(parents=True, exist_ok=True)
        for f in (SRC / d).glob("*.h"):
            shutil.copyfile(f, out / d / f.name)
    leagues = out / "gameday" / "leagues.h"
    text = leagues.read_text(encoding="utf-8")
    text, enums = re.subn(r"^  NWSL = 15\b", "  MADEUP = 40,\n  MADEOFF = 36,\n  NWSL = 15", text, flags=re.M)
    row = re.search(r'^    LEAGUE_ROW\(NWSL, ("nwsl", .*)\)\n', text, flags=re.M)
    if enums != 1 or row is None:
        sys.exit("made_up_league.py: leagues.h has no NWSL row to copy")
    made_up = ""
    for name in ("MADEOFF", "MADEUP"):
        columns = row.group(1).replace('"nwsl"', f'"{name.lower()}"').replace('"NWSL"', f'"{name}"')
        made_up += f"    LEAGUE_ROW({name}, {columns})\n"
    leagues.write_text(text[: row.end()] + made_up + text[row.end() :], encoding="utf-8")
    with open(out / "gameday" / "league_switches.h", "a", encoding="utf-8") as switches:
        switches.write("#define LEAGUE_MADEUP() 1\n#define LEAGUE_MADEOFF() 0\n")


main()
