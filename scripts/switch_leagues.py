#!/usr/bin/env python3
"""Turn leagues on or off in this checkout and rebuild the files that follow.

    switch_leagues.py all               every league on, as CI's second build has them
    switch_leagues.py on laliga pwhl    these on
    switch_leagues.py off nwsl          these off
    switch_leagues.py --selftest        test the switching, no writes

It changes components/gameday/league_switches.h, then runs build_home_teams.py
and build_web.py. Commit the result only to change what owners get.
"""

import subprocess
import sys
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPTS.parent / "components" / "gameday"))
from leagues_table import SWITCHES_H, SWITCH_RE, switches  # noqa: E402


def switched(text, names, on):
    """league_switches.h's text with the named leagues on or off."""
    unknown = sorted(set(names) - set(switches(text)))
    if unknown:
        raise SystemExit(f"not in league_switches.h: {', '.join(unknown)}")
    return SWITCH_RE.sub(lambda m: f"#define LEAGUE_{m[1]}() {int(on)}" if m[1] in names else m[0], text)


def selftest():
    text = "// NFL\n#define LEAGUE_NFL() 1\n#define LEAGUE_LIGUE1() 0\n"
    assert switched(text, ["LIGUE1"], True) == text.replace("() 0", "() 1")
    assert switched(text, ["NFL"], False) == text.replace("() 1", "() 0")
    assert switched(text, ["NFL"], True) == text
    for bad, words in (("#define LEAGUE_NFL() 2\n", "every line"), ("#define LEAGUE_NFL 1\n", "every line"),
                       (text + "#define LEAGUE_NFL() 0\n", "one per league")):
        try:
            switches(bad)
        except ValueError as ex:
            assert words in str(ex), ex
        else:
            raise AssertionError(f"read {bad!r}")
    try:
        switched(text, ["XFL"], True)
    except SystemExit as ex:
        assert "XFL" in str(ex)
    else:
        raise AssertionError("switched a league with no line")
    # The apps' tests read the API fixtures, so a racing series owners have is in them.
    root = SCRIPTS.parent
    keys = (root / "components" / "gameday" / "set_request.h").read_text(encoding="utf-8")
    left_out = (root / "tests" / "owner_keys.h").read_text(encoding="utf-8")
    api = "".join(p.read_text(encoding="utf-8") for p in (root / "tests" / "fixtures" / "api").glob("*.json"))

    def in_api(key):
        return all(k in api for k in (f'"{key}driver"', f'"{key}":', f'"{key}_read_s"'))

    assert in_api("f1") and '"f1driver"' in keys
    for key in (name.lower() for name, on in switches().items() if on):
        if f'"{key}driver"' in keys:
            assert in_api(key) and f'"{key}driver"' not in left_out, (
                f"{key.upper()} is on: add its driver, its state block and its ages to tests/fixtures/api, and take "
                "its driver out of tests/owner_keys.h")
    # PFL's key isn't a driver
    assert not switches()["PFL"] or ('"pflcards"' in api and '"pflcards"' not in left_out), (
        "PFL is on: add pflcards to tests/fixtures/api, and take it out of tests/owner_keys.h")
    print("switch_leagues selftest: ok")


def main(args):
    if args == ["--selftest"]:
        return selftest()
    if args == ["all"]:
        args = ["on", *switches()]
    if len(args) < 2 or args[0] not in ("on", "off"):
        raise SystemExit(__doc__)
    text = SWITCHES_H.read_text(encoding="utf-8")
    SWITCHES_H.write_text(switched(text, [a.upper() for a in args[1:]], args[0] == "on"), encoding="utf-8", newline="\n")
    print("on:", " ".join(k for k, v in switches().items() if v), flush=True)
    for script in ("build_home_teams.py", "build_web.py"):
        if subprocess.run([sys.executable, str(SCRIPTS / script)]).returncode:
            raise SystemExit(f"\n{script} stopped, and the switches are already changed. Fix what it names (a school "
                             "with no state needs a `college` line in scripts/home_metros.txt), then run this again.")


if __name__ == "__main__":
    main(sys.argv[1:])
