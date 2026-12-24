#!/usr/bin/env python3
"""What to test on the beta: one small file per pull request in beta-tests/.

    python3 scripts/beta_tests.py                     the lines in origin/dev that aren't in origin/main
    python3 scripts/beta_tests.py --ref origin/beta   the same for what is on beta now
    python3 scripts/beta_tests.py --json              for a script to read
    python3 scripts/beta_tests.py --selftest

beta-tests/README.md has the format. scripts/pr_check.py checks a pull
request's file with problems() below, and scripts/promote.py puts the list in
the promotion PR.
"""

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FOLDER = "beta-tests"
FILE = re.compile(rf"^{FOLDER}/(?!README\.md$)[^/]+\.md$")
LINE = re.compile(r"^- (try|bench)(?: \[([^\]]*)\])?: (\S.*)$")
RUNS = ("live-game", "power-cut", "restart", "wifi-outage", "espn-down", "update", "pictures", "effects", "pages",
        "playlists", "memory")
SHORTEST, LONGEST = 20, 220

# PRs opened before this (UTC, as GitHub writes created_at) predate the rule.
SINCE = "2026-12-28T06:00:00Z"


def parse(text):
    """([{"who", "run", "text"}], [what is wrong]) for one file."""
    tests, wrong = [], []
    for n, raw in enumerate(text.splitlines(), 1):
        if not raw.strip():
            continue
        m = LINE.match(raw.rstrip())
        if not m:
            wrong.append(f"line {n} isn't '- try: <what to do and what should happen>' or '- bench: ...'")
            continue
        who, run, words = m.groups()
        if run is not None and run not in RUNS:
            wrong.append(f"line {n} names the run [{run}]; there are {', '.join(RUNS)}")
        if words.startswith("<") or not SHORTEST <= len(words) <= LONGEST:
            wrong.append(f"line {n} should be {SHORTEST} to {LONGEST} characters: what to do and what should happen")
        tests.append({"who": who, "run": run, "text": words})
    if not tests and not wrong:
        wrong.append("it has no '- try:' or '- bench:' line")
    return tests, wrong


def problems(files):
    """What is wrong in {path: text}, one message each."""
    return [f"{path}: {w}." for path, body in files.items() for w in parse(body)[1]]


def predates(opened):
    """True for a PR opened before the check began. No time given: checked."""
    return bool(opened) and opened < SINCE


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True).stdout.decode("utf-8")


def paths(ref):
    names = git("ls-tree", "-r", "--full-tree", "--name-only", "-z", ref, "--", FOLDER).split("\0")
    return [p for p in names if FILE.match(p)]


def unreleased(ref="origin/dev", released="origin/main"):
    """[{"file", "who", "run", "text"}] for the files in ref that released lacks."""
    old = set(paths(released))
    return [{"file": p[len(FOLDER) + 1:-3], **t}
            for p in paths(ref) if p not in old for t in parse(git("show", f"{ref}:{p}"))[0]]


def markdown(tests):
    """The list for a pull request, or "" when there is none."""
    out = []
    for who, title in (("try", "Anyone on the beta can try"), ("bench", "On our test panels")):
        rows = [f"- [ ] {t['text']}" for t in tests if t["who"] == who]
        if rows:
            out.append(f"### {title}\n\n" + "\n".join(rows))
    return "\n\n".join(out)


def selftest():
    good = ("- try [power-cut]: Unplug the panel during a game. It comes back on the same game.\n\n"
            "- bench: Free memory holds steady through a night of games.\n")
    tests, wrong = parse(good)
    assert not wrong, wrong
    assert [(t["who"], t["run"]) for t in tests] == [("try", "power-cut"), ("bench", None)], tests
    assert tests[0]["text"] == "Unplug the panel during a game. It comes back on the same game."
    for bad in ("", "\n\n", "# Heading\n", "- tester: Unplug the panel during a game.\n", "- try: short\n",
                "- try:\n", "- try: <what to do and what should happen>\n", f"- try: {'x' * (LONGEST + 1)}\n",
                "- try [nope]: Unplug the panel during a game.\n", "- try []: Unplug the panel during a game.\n",
                "Unplug the panel during a game.\n"):
        assert parse(bad)[1], bad
    assert parse(good.replace("\n", "\r\n")) == (tests, [])
    assert problems({"beta-tests/a.md": good, "beta-tests/b.md": "x\n"})[0].startswith("beta-tests/b.md: line 1")
    assert FILE.match("beta-tests/power-cut-boot.md")
    for p in ("beta-tests/README.md", "beta-tests/a.txt", "beta-tests/a/b.md", "docs/beta-tests/a.md"):
        assert not FILE.match(p), p
    assert predates("2026-12-28T05:59:59Z") and not predates(SINCE) and not predates("") and not predates(None)
    md = markdown(tests)
    assert md.index("- [ ] Unplug") < md.index("On our test panels") < md.index("- [ ] Free memory"), md
    assert markdown([]) == "" and "test panels" not in markdown(tests[:1])
    print("beta_tests selftest ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--ref", default="origin/dev", help="list what this commit has")
    ap.add_argument("--released", default="origin/main", help="and this one lacks")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args()
    if args.selftest:
        selftest()
        return 0
    tests = unreleased(args.ref, args.released)
    print(json.dumps(tests, indent=1, ensure_ascii=False) if args.json else markdown(tests) or "Nothing listed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
