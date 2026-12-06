#!/usr/bin/env python3
"""Check that a PR description says what wasn't tested.

    BODY="<the PR description>" OPENED="<when the PR was opened>"         python3 scripts/not_tested_check.py --base origin/dev
    python3 scripts/not_tested_check.py --selftest

A PR into dev that changes firmware/, components/ or tests/ says in its
description what it didn't cover (a board, a layout, a league, hardware),
on its own line:

    Not tested: the scoreboard75 board, the two-panel layout

The line may be a bullet (`- ` or `* `), as in the PR template, the words
may be bold, and a few words may come before the colon ("Not tested on a
panel:"). It needs real text after the colon: the template's empty
`- Not tested:` and a `<placeholder>` don't count, and neither does a line
inside an HTML comment. When everything was covered, say what covered it:

    Not tested: nothing, ran the full game replay on both boards

The check began on Dec 5, 2026. A PR opened before that (OPENED, the
time GitHub says it was created) passes without the line.

The generated web bundles don't count as a firmware change, as in the docs
and changelog checks. scripts/promote.py writes the line into the release
prep PR it opens.
"""

import argparse
import os
import re
import subprocess
import sys

CHECKED = re.compile(r"^(firmware|components|tests)/")
GENERATED = re.compile(r"^firmware/web/(bundle|bundle-demo)\.js$")
COMMENT = re.compile(r"<!--.*?-->", re.S)
# An optional bullet or checkbox, optional bold around the words, a short
# qualifier allowed ("Not tested on a panel:"), then the answer: four
# characters or more, not the start of a <placeholder>.
LINE = re.compile(
    r"^[ \t]*(?:[-*][ \t]+)?(?:\[[ xX]\][ \t]+)?(?:\*\*|__)?not tested(?: [^:\n]{1,30})?(?:\*\*|__)?[ \t]*:(?:\*\*|__)?"
    r"[ \t]*([^\s<].{3,})$",
    re.I | re.M)
ANY = re.compile(r"^[ \t]*(?:[-*][ \t]+)?(?:\[[ xX]\][ \t]+)?(?:\*\*|__)?not tested\b.*$", re.I | re.M)

# PRs opened before this (UTC, as GitHub writes created_at) predate the rule.
SINCE = "2026-12-05T00:00:00Z"

ERROR = ("This PR changes firmware/, components/ or tests/ but its description doesn't say what "
         "wasn't tested. Add a line to the PR description: 'Not tested: <a board, a layout, a league, "
         "hardware>'. If everything was covered, say what covered it: 'Not tested: nothing, <what "
         "covered it>'. The template's empty '- Not tested:' line doesn't count.")


def checked_paths(paths):
    """The changed paths this check covers."""
    return [p for p in paths if CHECKED.match(p) and not GENERATED.match(p)]


def clean(body):
    """body with plain line endings and no HTML comments."""
    return COMMENT.sub("", (body or "").replace("\r\n", "\n").replace("\r", "\n"))


def answer(body):
    """The text of the description's Not tested line, or None."""
    m = LINE.search(clean(body))
    return m.group(1).strip() if m else None


def predates(opened):
    """True for a PR opened before the check began. No time given: checked."""
    return bool(opened) and opened < SINCE


def changed(base):
    out = subprocess.run(["git", "diff", "--name-only", f"{base}...HEAD"],
                         check=True, capture_output=True, text=True).stdout
    return out.split()


def selftest():
    good = "## How it was tested\n\n- [x] `make -C tests` passes\n- Not tested: the two-panel layout\n"
    assert answer(good) == "the two-panel layout", answer(good)
    # Missing, and the template's line left empty.
    assert answer("## What and why\n\nMoves a label.\n") is None
    assert answer("- Not tested:\n\n## Checklist\n") is None
    assert answer("- Not tested:   \n") is None
    assert answer("Not tested: <what>\n") is None
    assert answer("Not tested: n/a\n") is None
    # Inside an HTML comment it doesn't count, on one line or several.
    assert answer("<!-- Not tested: the scoreboard75 board -->\n") is None
    assert answer("<!--\nNot tested: the scoreboard75 board\n-->\n- Not tested:\n") is None
    assert answer("<!-- a note -->\nNot tested: the Waveshare board\n") == "the Waveshare board"
    # Bullets, a checkbox, bold, any case.
    assert answer("* Not tested: hardware\n") == "hardware"
    assert answer("- [ ] Not tested: hardware\n") == "hardware"
    assert answer("**Not tested:** the NHL\n") == "the NHL"
    assert answer("- **Not tested**: the NHL\n") == "the NHL"
    assert answer("not tested: the NHL\n") == "the NHL"
    assert answer("Not tested on a panel: a live race\n") == "a live race"
    assert answer("- Not tested on hardware:\n") is None
    # Nothing left out is an answer when it says what covered it.
    assert answer("Not tested: nothing, host tests cover the parser\n") == "nothing, host tests cover the parser"
    # Not at the start of a line, it's a sentence, not the line.
    assert answer("I have not tested: the NHL\n") is None
    # CRLF and bare CR line endings, as GitHub sends a description typed in a browser.
    assert answer("## How it was tested\r\n\r\n- Not tested: the MLS pages\r\n") == "the MLS pages"
    assert answer("- Not tested:\r\n## Checklist\r\n") is None
    assert answer("- Not tested: the MLS pages\r- [x] ok\r") == "the MLS pages"
    assert answer(None) is None
    # A PR opened before the check began passes; no time given is checked.
    assert predates("2026-12-04T23:59:59Z")
    assert predates("2026-11-20T08:00:00Z")
    assert not predates("2026-12-05T00:00:00Z")
    assert not predates("2027-01-02T10:00:00Z")
    assert not predates("")
    assert not predates(None)
    # Which PRs it applies to.
    assert checked_paths(["firmware/gameday.yaml", "README.md"]) == ["firmware/gameday.yaml"]
    assert checked_paths(["tests/web/package.json", "components/gameday/gameday.cpp"]) == [
        "tests/web/package.json", "components/gameday/gameday.cpp"]
    assert checked_paths(["firmware/web/bundle.js", "firmware/web/bundle-demo.js", "docs/wiki/x.md"]) == []
    assert checked_paths(["scripts/promote.py", ".github/workflows/build.yml"]) == []
    # The release prep PR changes firmware/gameday-common.yaml, and its
    # description from scripts/promote.py passes.
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import promote
    assert checked_paths(["CHANGELOG.md", promote.YAML]) == [promote.YAML]
    assert answer(promote.prep_body("2026.12.0")), promote.prep_body("2026.12.0")
    print("selftest ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--base", help="git ref to compare with, like origin/dev")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args()
    if args.selftest:
        selftest()
        return 0
    if not args.base:
        ap.error("--base is needed, with the PR description in BODY")
    opened = os.environ.get("OPENED", "")
    if predates(opened):
        print(f"Opened {opened}, before the check began ({SINCE}), so no Not tested line is needed.")
        return 0
    paths = checked_paths(changed(args.base))
    if not paths:
        print("No change under firmware/, components/ or tests/, so no Not tested line is needed.")
        return 0
    print("Changes under firmware/, components/ or tests/:")
    print("\n".join(paths))
    body = os.environ.get("BODY", "")
    found = answer(body)
    if found:
        print(f"The description says what wasn't tested: {found}")
        return 0
    near = ANY.findall(clean(body))
    if near:
        print("These lines don't give an answer yet:")
        print("\n".join(near))
    print(f"::error::{ERROR}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
