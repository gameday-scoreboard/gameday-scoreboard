#!/usr/bin/env python3
"""Check that the changes since the last release are ready to ship as they stand.

    python3 scripts/changelog_check.py                       # the files as they are
    python3 scripts/changelog_check.py --show                # the next release's notes so far
    python3 scripts/changelog_check.py --base origin/dev     # also: released sections unchanged
    python3 scripts/changelog_check.py --base origin/dev --need-change
    python3 scripts/changelog_check.py --selftest

Each PR puts its line in a file of its own in changelog/ (the format is in
changelog/README.md), so two PRs never edit the same spot. fold() below puts
the files together into CHANGELOG.md's `## Unreleased` section, after any
line that is there already, and everything that reads the unreleased changes
goes through it. dev stays release-ready, so the promotion only writes that
section under the version and deletes the files (scripts/promote.py). That
works when the section has its released shape:

- `## Unreleased`, when there is one, is the first `##` heading.
- With any bullets, its first line is a plain summary line under 240
  characters (the update summary on the device page), then the groups
  `### ⚠️ Heads up`, `### ✨ New` and `### 🐛 Fixes`, in that order.
- Each bullet sits in a group and starts with an emoji.

With --base, every released `## vX.Y.Z` section in the base must be the same
in this file: a released section stays as it shipped. A version section counts
as released once its `vX.Y.Z` tag exists; until then (prepped, on beta, not
shipped) it can still take a line, or fold into the next version's. --need-change also
fails when the Unreleased section is the same as the base's, for a PR that
changes the firmware and so owes it a line.
"""

import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHANGELOG = ROOT / "CHANGELOG.md"
SECTION = re.compile(r"^## (.+?)\s*$", re.M)
GROUPS = ["### ⚠️ Heads up", "### ✨ New", "### 🐛 Fixes"]
SUMMARY_MAX = 240

FOLDER = "changelog"
FILE = re.compile(rf"^{FOLDER}/(?!README\.md$)\w[\w.-]*\.md$", re.ASCII)
LINE = re.compile(r"^- (heads-up|new|fix|summary): (\S.*)$")
KINDS = dict(zip(("heads-up", "new", "fix"), GROUPS))

# A PR opened before this (UTC, as GitHub writes created_at) may still have its
# line in CHANGELOG.md itself.
SINCE = "2027-01-05T06:00:00Z"


def sections(text):
    """{heading: body} for every `## ` heading, in file order."""
    marks = list(SECTION.finditer(text))
    out = {}
    for i, m in enumerate(marks):
        end = marks[i + 1].start() if i + 1 < len(marks) else len(text)
        out[m.group(1)] = text[m.end():end].strip("\n")
    return out


def parse(text):
    """([(kind, words)], [what is wrong]) for one file in changelog/."""
    rows, wrong = [], []
    for n, raw in enumerate(text.splitlines(), 1):
        if not raw.strip():
            continue
        m = LINE.match(raw.rstrip())
        if not m:
            wrong.append(f"line {n} isn't '- new: <emoji> <what changed>', or the same with heads-up, fix or summary")
            continue
        kind, words = m.groups()
        if kind != "summary" and words[0].isascii():
            wrong.append(f"line {n} doesn't start with an emoji after '{kind}:'")
        if kind == "summary" and len(words) > SUMMARY_MAX:
            wrong.append(f"line {n}, the summary, is {len(words)} characters; keep it under {SUMMARY_MAX}")
        if kind == "summary" and words[-1] not in ".!?":
            wrong.append(f"line {n}, the summary, doesn't end in a full stop; the next file's goes right after it")
        rows.append((kind, words))
    if sum(kind == "summary" for kind, _ in rows) > 1:
        wrong.append("it has more than one summary line")
    if not rows and not wrong:
        wrong.append("it has no line")
    return rows, wrong


def predates(opened):
    """True for a PR opened before SINCE. No time given: it isn't open yet, so now."""
    return (opened or time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())) < SINCE


def file_problems(files):
    """What is wrong in {path: text}, one message each."""
    return [f"{path}: {w}." for path, body in files.items() for w in parse(body)[1]]


def bullets(body):
    return [l.rstrip() for l in body.splitlines() if l.startswith("- ")]


def summaries(text, files):
    """([summary lines used], [paths whose summary has no room]). CHANGELOG.md's
    own comes first, then the files' by name, while they fit in SUMMARY_MAX.
    One with `Important:` goes before them all: panels read it as the first word."""
    own = next((l.strip() for l in sections(text).get("Unreleased", "").splitlines() if l.strip()), "")
    found = [("CHANGELOG.md", own)] if own and not own.startswith(("#", "- ")) else []
    found += [(p, words) for p in sorted(files) for kind, words in parse(files[p])[0] if kind == "summary"]
    used, left = [], []
    for path, words in sorted(found, key=lambda f: not f[1].startswith("Important:")):
        fits = len(" ".join([*used, words])) <= SUMMARY_MAX
        (used if fits else left).append(words if fits else path)
    return used, left


def fold(text, files):
    """CHANGELOG text with every line of files, {path: text}, under `## Unreleased`."""
    if not files:
        return text
    groups, group = {g: [] for g in GROUPS}, None
    for l in sections(text).get("Unreleased", "").splitlines():
        if l.startswith("### "):
            group = l.rstrip()
        elif l.startswith("- ") and group in groups:
            groups[group].append(l.rstrip())
    for path in sorted(files):
        for kind, words in parse(files[path])[0]:
            if kind != "summary":
                groups[KINDS[kind]].append(f"- {words}")
    parts = ["## Unreleased", " ".join(summaries(text, files)[0])]
    parts += [f"{g}\n\n" + "\n".join(rows) for g, rows in groups.items() if rows]
    section = "\n\n".join(p for p in parts if p) + "\n\n"
    # Over the section that is there, or above the newest release.
    m = re.search(r"^## Unreleased[ \t]*$.*?(?=^## |\Z)", text, re.M | re.S) or re.search(r"(?=^## )|\Z", text, re.M)
    return (text[:m.start()] + section + text[m.end():]).rstrip("\n") + "\n"


def check(text, files):
    """Problems with the unreleased changes: CHANGELOG text and {path: text} from changelog/."""
    return (file_problems(files) + check_unreleased(text, need_summary=not files)
            or check_unreleased(fold(text, files)))


def check_unreleased(text, need_summary=True):
    """Problems with the Unreleased section, as a list of messages."""
    secs = sections(text)
    if "Unreleased" not in secs:
        return []
    problems = []
    if next(iter(secs)) != "Unreleased":
        problems.append("`## Unreleased` has to be the first `##` heading, above the released versions.")
    lines = [l.rstrip() for l in secs["Unreleased"].splitlines()]
    body = [l for l in lines if l.strip()]
    if not any(l.startswith("- ") for l in body):
        return problems
    first = body[0]
    has_summary = not (first.startswith("#") or first.startswith("- "))
    if not has_summary:
        if need_summary:
            problems.append("The next release has no summary line yet. Add '- summary: <a plain sentence or two>' to your "
                            f"file in {FOLDER}/.")
    elif len(first) > SUMMARY_MAX:
        problems.append(f"The summary line under `## Unreleased` is {len(first)} characters; keep it under {SUMMARY_MAX}.")
    group = None
    seen = []
    for l in body[1 if has_summary else 0:]:
        if l.startswith("### "):
            if l not in GROUPS:
                problems.append(f"'{l}' isn't one of the groups: {', '.join(GROUPS)}.")
                continue
            if seen and GROUPS.index(l) <= GROUPS.index(seen[-1]):
                problems.append(f"'{l}' is out of order or repeated; the groups go {', '.join(GROUPS)}.")
            seen.append(l)
            group = l
        elif l.startswith("- "):
            if group is None:
                problems.append(f"Bullet outside a group: {l[:60]}")
            elif l[2:3].isascii():
                problems.append(f"Bullet doesn't start with an emoji: {l[:60]}")
        elif group is not None:
            problems.append(f"Only bullets go under a group: {l[:60]}")
        else:
            problems.append(f"One summary line only, then the groups: {l[:60]}")
    return problems


def check_against(base_text, text, need_change, tags=None):
    """tags: the release tags that exist. None treats every version section
    as released."""
    problems = []
    base, head = sections(base_text), sections(text)
    pending_changed = False
    for heading, body in base.items():
        if heading == "Unreleased" or not heading.startswith("v"):
            continue
        if heading not in head:
            if tags is not None and heading not in tags:
                # Never tagged, so never shipped: folded into the next version's section.
                pending_changed = True
            else:
                problems.append(f"The released section `## {heading}` is gone.")
        elif tags is not None and heading not in tags:
            pending_changed = pending_changed or head[heading] != body
        elif head[heading] != body:
            problems.append(f"The released section `## {heading}` changed. A released section stays as it shipped: "
                            f"put the change in {FOLDER}/.")
    if need_change and head.get("Unreleased", "") == base.get("Unreleased", "") and not pending_changed:
        problems.append(f"This PR changes the firmware but adds no line in {FOLDER}/.")
    return problems


def release_tags():
    out = subprocess.run(["git", "tag", "--list", "v*"], check=True, capture_output=True, text=True).stdout
    return set(out.split())


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True).stdout.decode("utf-8")


def files_at(ref):
    """{path: text} for changelog/ in a commit."""
    names = git("ls-tree", "-r", "--full-tree", "--name-only", "-z", ref, "--", FOLDER).split("\0")
    return {p: git("show", f"{ref}:{p}") for p in names if FILE.match(p)}


def files_here(root=ROOT):
    """{path: text} for changelog/ in a checkout."""
    found = {f"{FOLDER}/{f.name}": f for f in sorted((root / FOLDER).glob("*.md"))}
    return {p: f.read_text(encoding="utf-8") for p, f in found.items() if FILE.match(p)}


def selftest():
    head = "# Changelog\n\nIntro.\n\n"
    v1 = "## v2026.11.1\n\nSummary.\n\n### ✨ New\n\n- 🗓️ Old thing\n"
    good = head + "## Unreleased\n\nBig plays come to hockey.\n\n### ✨ New\n\n- 🏒 Hat tricks\n\n### 🐛 Fixes\n\n- ⭐ Favorites\n\n" + v1
    assert check_unreleased(good) == [], check_unreleased(good)
    assert check_unreleased(head + v1) == []
    # An empty Unreleased (headings only) is fine.
    assert check_unreleased(head + "## Unreleased\n\n" + v1) == []
    no_summary = good.replace("Big plays come to hockey.\n\n", "")
    assert [p for p in check_unreleased(no_summary)] == [
        "The next release has no summary line yet. Add '- summary: <a plain sentence or two>' to your file in changelog/."]
    assert check_unreleased(no_summary, need_summary=False) == []
    long = good.replace("Big plays come to hockey.", "x" * 241)
    assert any("241" in p for p in check_unreleased(long))
    order = good.replace("### ✨ New\n\n- 🏒 Hat tricks\n\n### 🐛 Fixes\n\n- ⭐ Favorites",
                         "### 🐛 Fixes\n\n- ⭐ Favorites\n\n### ✨ New\n\n- 🏒 Hat tricks")
    assert any("order" in p for p in check_unreleased(order))
    assert any("emoji" in p for p in check_unreleased(good.replace("- 🏒 Hat", "- Hat")))
    assert any("groups" in p for p in check_unreleased(good.replace("### ✨ New", "### New stuff")))
    below = head + v1 + "\n## Unreleased\n\nS.\n\n### ✨ New\n\n- 🏒 x\n"
    assert any("first" in p for p in check_unreleased(below))
    # A released section stays as it shipped.
    assert check_against(good, good, False) == []
    edited = good.replace("- 🗓️ Old thing", "- 🗓️ Old thing\n- 🏒 Snuck in")
    assert any("v2026.11.1" in p for p in check_against(good, edited, False))
    # The prep renames Unreleased to a new version: allowed.
    renamed = good.replace("## Unreleased", "## v2026.11.2")
    assert check_against(good, renamed, False) == []
    # A firmware PR owes the section a line.
    assert check_against(good, good, True)
    more = good.replace("- ⭐ Favorites", "- ⭐ Favorites\n- 🏷️ Logos")
    assert check_against(good, more, True) == []
    assert check_against(head + v1, good, True) == []
    # A version that isn't tagged yet (prepped, on beta) can still take a line,
    # and that line counts as the PR's changelog change.
    assert check_against(good, edited, True, tags=set()) == []
    assert any("v2026.11.1" in p for p in check_against(good, edited, False, tags={"v2026.11.1"}))
    # An untagged section folded away is fine; a tagged one stays.
    gone = good.replace(v1, "")
    assert check_against(good, gone, True, tags=set()) == []
    assert any("gone" in p for p in check_against(good, gone, False, tags={"v2026.11.1"}))
    selftest_files(head, v1, good)
    print("selftest ok")


def selftest_files(head, v1, good):
    a, b, c = (f"{FOLDER}/{n}.md" for n in "abc")
    hockey = "- summary: Big plays come to hockey.\n- new: 🏒 Hat tricks\n"
    # The files alone make the section people used to write by hand.
    assert fold(head + v1, {b: "- fix: ⭐ Favorites\n", a: hockey}) == good
    assert fold(good, {}) == good and fold(head + v1, {}) == head + v1
    # Lines already in CHANGELOG.md stay, and the files' go after them, by file name.
    both = fold(good, {b: "- new: ⛳ Golf\n", a: "- heads-up: 🏡 Update first\n- new: 🏀 Dunks\r\n"})
    assert sections(both)["Unreleased"] == (
        "Big plays come to hockey.\n\n### ⚠️ Heads up\n\n- 🏡 Update first\n\n### ✨ New\n\n- 🏒 Hat tricks\n- 🏀 Dunks\n- ⛳ Golf"
        "\n\n### 🐛 Fixes\n\n- ⭐ Favorites"), both
    assert both.endswith(v1) and check(good, {b: "- new: ⛳ Golf\n"}) == [] and fold("# Changelog\n", {b: "- new: ⛳ Golf\n"})
    # Summaries join while they fit, and a file whose summary doesn't is named.
    long = f"- summary: {'x' * 230}.\n- new: ⛳ Golf\n"
    assert summaries(head + v1, {a: hockey, b: "- summary: Golf too.\n"}) == (["Big plays come to hockey.", "Golf too."], [])
    assert summaries(good, {b: long, c: "- summary: Golf too.\n"}) == (["Big plays come to hockey.", "Golf too."], [b])
    assert summaries(good, {b: "- summary: Important: scores are back.\n"})[0][0] == "Important: scores are back."
    assert any("no summary" in p for p in check(head + v1, {a: "- new: ⛳ Golf\n"}))
    assert check(head + v1, {a: hockey}) == [] and check(good, {}) == [] and check(head + v1, {}) == []
    for bad in ("", "- ⛳ Golf\n", "- new: Golf\n", "- new:\n", "### ✨ New\n", "- fixes: ⛳ Golf\n", "* new: ⛳ Golf\n",
                f"- summary: {'x' * 240}.\n", "- summary: Golf is here\n", "- summary: A.\n- summary: B.\n", "Golf\n"):
        assert check(good, {a: bad}), bad
    assert check(good.replace("- 🏒 Hat", "- Hat"), {a: "- new: ⛳ Golf\n"})
    assert FILE.match("changelog/power-cut-boot.md")
    for p in ("changelog/README.md", "changelog/a.txt", "changelog/a/b.md", "docs/changelog/a.md", "CHANGELOG.md"):
        assert not FILE.match(p), p


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--base", help="git ref to compare with, like origin/dev")
    ap.add_argument("--need-change", action="store_true",
                    help="fail when the Unreleased section is the same as the base's")
    ap.add_argument("--show", action="store_true", help="print the next release's notes so far")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args()
    if args.selftest:
        selftest()
        return 0
    text, files = CHANGELOG.read_text(encoding="utf-8"), files_here()
    if args.show:
        print(sections(fold(text, files)).get("Unreleased") or "Nothing yet.")
        return 0
    problems = check(text, files)
    if args.base:
        base = fold(git("show", f"{args.base}:CHANGELOG.md"), files_at(args.base))
        problems += check_against(base, fold(text, files), args.need_change, release_tags())
    for p in problems:
        print(f"::error file=CHANGELOG.md::{p}")
    if not problems:
        print("The changelog is ready to release as it stands.")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
