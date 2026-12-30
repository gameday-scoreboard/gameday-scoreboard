#!/usr/bin/env python3
"""What a beta tells the people on it: what's new, and what to try.

    python3 scripts/beta_notes.py <version> [--ref HEAD] [--before HEAD^1] [--out FILE]
    python3 scripts/beta_notes.py --selftest

build.yml's publish-beta job puts the answer on the site beside the beta's
manifest, as firmware/<board>-beta/beta-notes.json. The device page and the
phone apps read it from there and show it once, on a panel with Follow beta
on that runs that version:

    {"v": 1, "version": "2026.12.2-beta.3260",
     "new": ["one plain sentence", ...],             at most three
     "changes": ["every changelog line", ...],       all of them
     "try": [{"do": "...", "see": "..."}, ...]}      all of them

The changelog is CHANGELOG.md with the lines in changelog/ put in
(scripts/changelog_check.py). Only what the beta before didn't have is in it. The beta before is --before:
beta only moves by merging dev, so it is the first parent of the new commit.
"new" is the sentences of the changelog's summary line that the beta before
didn't have, and empty when it had them all: the page and the apps then show
the first of "changes". "try" is the `- try:` lines in beta-tests/.
"""

import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import beta_tests  # noqa: E402
import changelog_check  # noqa: E402

SHORT = 3


def plain(text):
    """A changelog line without its Markdown."""
    text = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", text)
    return re.sub(r"\*\*|`", "", text).strip()


def sentences(text):
    return [s for s in re.split(r"(?<=[.!?])\s+(?=[A-Z0-9])", text.strip()) if s]


def newest(changelog, old=()):
    """(summary, [lines]) the changelog's top sections have and old, the beta before's lines, lacks.

    Two sections when a line reached dev after the release prep: Unreleased, and the version under it."""
    summary, lines = "", []
    for section in re.split(r"^## (?!#)", changelog, flags=re.M)[1:]:
        rows = section.splitlines()[1:]
        fresh = [r for r in (plain(r[2:]) for r in rows if r.startswith("- ")) if r not in old]
        if not fresh:
            continue
        lines += fresh
        lead = plain(next(r for r in rows if r.strip()))
        if not summary and not lead.startswith(("#", "- ")) and lead not in old:
            summary = lead
    return summary, lines


def split_try(text):
    """What to do, and the last sentence: what should happen."""
    *do, see = sentences(text)
    return {"do": " ".join(do), "see": see} if do else {"do": see, "see": ""}


def notes(version, now, before, tests):
    """The document, or None when the beta before had it all. now and before are changelogs."""
    summary, changes = newest(now, {plain(r[2:] if r.startswith("- ") else r) for r in before.splitlines()})
    # The summary is several files' sentences in one line, so one new sentence makes the whole line new.
    had = {s for r in before.splitlines() if not r.startswith(("#", "- ")) for s in sentences(plain(r))}
    new = [s for s in sentences(summary) if s not in had]
    tries = [split_try(t["text"]) for t in tests if t["who"] == "try"]
    if not changes and not tries:
        return None
    return {"v": 1, "version": version, "new": new[:SHORT], "changes": changes, "try": tries}


def selftest():
    before = "# Changelog\n\nFormat: words.\n\n## v2026.12.1\n\nOld summary.\n\n### ✨ New\n\n- 🏈 Old line\n"
    now = before.replace("## v2026.12.1", "## v2026.12.2\n\nSee **two** games at once. Weather is new. "
                         "Golf too. And more.\n\n### ✨ New\n\n- 📺 **Games on screen** is [new](https://x.y)\n"
                         "- 🌤️ Weather\n\n## v2026.12.1")
    tests = [{"who": "try", "text": "Unplug it. Plug it in at 7.5 volts. It comes back on the game."},
             {"who": "bench", "text": "Memory holds steady."}, {"who": "try", "text": "Look at the Weather page"}]
    d = notes("2026.12.2-beta.9", now, before, tests)
    assert d["new"] == ["See two games at once.", "Weather is new.", "Golf too."], d
    assert d["changes"] == ["📺 Games on screen is new", "🌤️ Weather"], d
    assert d["try"] == [{"do": "Unplug it. Plug it in at 7.5 volts.", "see": "It comes back on the game."},
                        {"do": "Look at the Weather page", "see": ""}], d
    # The next beta of the same release: the summary was in the one before.
    later = now.replace("- 🌤️ Weather\n", "- 🌤️ Weather\n- ⛳ Golf\n")
    d = notes("2026.12.2-beta.12", later, now, [])
    assert d["new"] == [] and d["changes"] == ["⛳ Golf"] and d["try"] == [], d
    # The release prep only renames Unreleased, which is nothing new.
    assert notes("x", now, now.replace("## v2026.12.2", "## Unreleased"), []) is None
    assert notes("x", now, now, tests)["new"] == []
    # A line that reached dev after the prep is in a file, and the version's own lines still count.
    late = changelog_check.fold(now, {"changelog/golf.md": "- new: ⛳ Golf\n"})
    d = notes("x", late, before, [])
    assert d["new"][0] == "See two games at once." and d["changes"] == ["⛳ Golf", "📺 Games on screen is new", "🌤️ Weather"], d
    assert notes("x", late, now, [])["changes"] == ["⛳ Golf"]
    # Nothing new in the files, and one more line in the version's section under them.
    more = late.replace("- 🌤️ Weather\n", "- 🌤️ Weather\n- 🏒 Hockey\n")
    assert notes("x", more, late, [])["changes"] == ["🏒 Hockey"]
    # A second file's sentence joins the summary: only that one is new.
    one = {"changelog/a.md": "- summary: Golf is here. Hockey too. Tennis as well.\n- new: ⛳ Golf\n"}
    two = {**one, "changelog/b.md": "- summary: Posters are new.\n- new: 🪧 Posters\n"}
    d = notes("x", changelog_check.fold(before, two), changelog_check.fold(before, one), [])
    assert d["new"] == ["Posters are new."] and d["changes"] == ["🪧 Posters"], d
    assert newest("# Changelog\n") == ("", []) and newest("## Unreleased\n\n### New\n\n- a\n") == ("", ["a"])
    print("beta_notes selftest ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("version", nargs="?")
    ap.add_argument("--ref", default="HEAD")
    ap.add_argument("--before", help="the beta before (default: the first parent of --ref)")
    ap.add_argument("--out", type=Path)
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args()
    if args.selftest:
        selftest()
        return 0
    if not args.version:
        ap.error("which version?")
    before = args.before or args.ref + "^1"
    now, old = (changelog_check.fold(beta_tests.git("show", f"{r}:CHANGELOG.md"), changelog_check.files_at(r))
                for r in (args.ref, before))
    doc = notes(args.version, now, old, beta_tests.unreleased(args.ref, before))
    if doc is None:
        print("Nothing new since the beta before, so no notes.")
        return 0
    text = json.dumps(doc, ensure_ascii=False, indent=1) + "\n"
    if args.out:
        args.out.write_text(text, encoding="utf-8", newline="\n")
        print(f"{args.out}: {len(doc['changes'])} changes, {len(doc['try'])} to try")
    else:
        print(text, end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
