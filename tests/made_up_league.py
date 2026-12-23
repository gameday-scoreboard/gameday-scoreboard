"""Copies the firmware's headers into build/league40/ with a
made-up league at League value 40, for test_many_leagues.cpp: the row is the
NWSL's under another name, so it keeps up with kLeagues' columns.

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
    text, enums = re.subn(r"^  NWSL = 15\b", "  MADEUP = 40,\n  NWSL = 15", text, flags=re.M)
    row = re.search(r'^    .*\bNWSL, ("nwsl", .*)[)}],?\n', text, flags=re.M)
    if enums != 1 or row is None:
        sys.exit("made_up_league.py: leagues.h has no NWSL row to copy")
    columns = row.group(1).replace('"nwsl"', '"madeup"').replace('"NWSL"', '"MADEUP"')
    made_up = "    {League::MADEUP, " + columns + "},\n"
    leagues.write_text(text[: row.end()] + made_up + text[row.end() :], encoding="utf-8")


main()
