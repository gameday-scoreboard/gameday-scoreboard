#!/usr/bin/env python3
"""Showing (the page select, "Select Page" in Home Assistant) is for screens:
the Scoreboard, the Clock, Effects, the Smart board, Flights, Weather. A sport
or an event is followed under Favorites or Live games and drawn by the
Scoreboard; it doesn't get a Showing option of its own. This lists the
options a pull request adds to Showing against its base branch, so CI can
hold it until the repo owner says yes (the showing-ok label).

Showing's options are the page manager's pages (`friendly_name:` in
firmware/**/*.yaml) and the Clock page from hub75-studio
(`page_friendly_name:`).

  python3 scripts/showing_check.py               this tree's options
  python3 scripts/showing_check.py origin/dev    the ones added since origin/dev,
                                                 exit 1 when there are any
  python3 scripts/showing_check.py --selftest
"""
import pathlib
import re
import subprocess
import sys

FRIENDLY = re.compile(r'^\s*friendly_name:\s*["\']?(.*?)["\']?\s*(?:#.*)?$')
CLOCK = re.compile(r'^\s*page_friendly_name:\s*["\']?(.*?)["\']?\s*(?:#.*)?$')
TOP_KEY = re.compile(r"^[A-Za-z_][\w-]*:")
ROOT = pathlib.Path(__file__).resolve().parent.parent


def options(texts):
    """Showing's options in the YAML texts given: friendly_name inside a
    top-level lvgl_page_manager: block, and hub75-studio's page_friendly_name."""
    found = set()
    for text in texts:
        in_manager = False
        for line in text.splitlines():
            if TOP_KEY.match(line):
                in_manager = line.startswith("lvgl_page_manager:")
                continue
            m = CLOCK.match(line) or (in_manager and FRIENDLY.match(line))
            if m and m.group(1):
                found.add(m.group(1))
    return found


def tree_texts():
    # Not ESPHome's own build folder (firmware/.esphome), whose cached
    # packages have pages of their own; git ignores it, as ref_texts does.
    paths = (ROOT / "firmware").rglob("*.yaml")
    return [p.read_text(encoding="utf-8") for p in sorted(paths) if not any(part.startswith(".") for part in p.relative_to(ROOT).parts)]


def ref_texts(ref):
    def git(*args):
        return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, text=True).stdout

    names = git("ls-tree", "-r", "--name-only", ref, "firmware").split()
    return [git("show", f"{ref}:{n}") for n in names if n.endswith(".yaml")]


def selftest():
    page = 'lvgl_page_manager:\n  pages:\n    - page: gd_x\n      friendly_name: "Flights"\n      order: 30\n'
    clock = "      - path: packages/pages/clock.yaml\n        vars:\n          page_friendly_name: \"Clock\"\n"
    plain = "lvgl_page_manager:\n  pages:\n    - page: gd_w\n      friendly_name: Weather  # the forecast\n"
    quoted = "lvgl_page_manager:\n  pages:\n    - page: gd_s\n      friendly_name: 'Smart board'\n"
    device = "substitutions:\n  friendly_name: Game Day Scoreboard\nesphome:\n  friendly_name: ${friendly_name}\n"
    got = options([page, clock, plain, quoted, device, "lvgl_page_manager:\n  friendly_name:\n"])
    assert got == {"Flights", "Clock", "Weather", "Smart board"}, got
    assert options(["# friendly_name is set below\n"]) == set()
    f1 = 'lvgl_page_manager:\n  pages:\n    - page: gd_f1\n      friendly_name: "F1"\n'
    added = options([page, plain, f1]) - options([page, plain])
    assert added == {"F1"}, added
    here = options(tree_texts())
    for screen in ("Scoreboard", "Clock", "Effects", "Smart board", "Flights", "Weather"):
        assert screen in here, f"{screen} not found in this tree's Showing: {sorted(here)}"
    print("showing_check selftest ok")


def main(argv):
    if argv[1:] == ["--selftest"]:
        selftest()
        return 0
    head = options(tree_texts())
    if len(argv) == 1:
        print("\n".join(sorted(head)))
        return 0
    added = sorted(head - options(ref_texts(argv[1])))
    if not added:
        print("Showing adds nothing: " + ", ".join(sorted(head)))
        return 0
    print("Showing adds: " + ", ".join(added))
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
