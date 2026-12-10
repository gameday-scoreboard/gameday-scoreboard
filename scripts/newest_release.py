"""Fail when a newer release is already out than the tag being published.

A release's deploy replaces the whole site, the update manifests included. So
Build run again on an older tag would put that older version back as the
current one, and panels would never be offered the newer. To go back to older
code, release it under a new, higher number.

Publishing the newest release again is fine. Only tags like v2026.12.1 count.

  gh release list --json tagName | python3 scripts/newest_release.py v2026.12.1
  python3 scripts/newest_release.py --selftest
"""

import json
import re
import sys


def number(tag):
    """(2026, 12, 1) for v2026.12.1, None for any other tag."""
    m = re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)", tag)
    return tuple(int(n) for n in m.groups()) if m else None


def problem(tag, released):
    """Why tag mustn't be published over the released tags, or None."""
    mine = number(tag)
    if mine is None:
        return f"{tag} isn't a release tag like v2026.12.1."
    newest = max((t for t in released if number(t)), key=number, default=tag)
    if number(newest) > mine:
        return (f"{newest} is already out, and publishing {tag} would put the older version back on the site. "
                "To go back to older code, release it under a new, higher number.")
    return None


def selftest():
    cases = [
        # (tag, released tags, refused)
        ("v2026.12.1", ["v2026.12.2", "v2026.12.0"], True),
        ("v2026.12.2", ["v2026.12.2", "v2026.12.0"], False),
        ("v2026.12.3", ["v2026.12.2", "v2026.12.0"], False),
        ("v2026.9.3", ["v2026.10.0"], True),
        ("v2026.10.0", ["v2026.9.3", "v1.5.5"], False),
        ("v1.5.5", ["v2026.10.0"], True),
        # The list's order doesn't matter
        ("v2026.12.1", ["v2026.11.7", "v2026.12.2"], True),
        ("v2026.12.1", ["beta-firmware", "v2026.11.7"], False),
        ("v2026.12.1", [], False),
        ("v2026.12", ["v2026.11.7"], True),
    ]
    bad = 0
    for tag, released, want in cases:
        got = problem(tag, released) is not None
        print(f"{'ok ' if got == want else 'BAD'}  {tag} over {released}: {'refused' if got else 'published'}")
        bad += got != want
    return 1 if bad else 0


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    why = problem(sys.argv[1], [r["tagName"] for r in json.load(sys.stdin)])
    if why:
        print(f"::error::{why}")
        return 1
    print(f"No release newer than {sys.argv[1]} is out.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
