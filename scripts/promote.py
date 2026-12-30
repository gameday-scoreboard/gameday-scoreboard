#!/usr/bin/env python3
"""Promote dev to beta: name the release on dev, then open the dev-to-beta PR.

    python3 scripts/promote.py              # do it
    python3 scripts/promote.py --dry-run    # say what it would do, change nothing
    python3 scripts/promote.py --selftest

dev stays ready to release (the PR checks in docs-check.yml keep the lines in
changelog/ in their released shape and keep "Coming in the next release"
notes out of the docs), so naming the release is mechanical:

1. Check origin/dev: the unreleased changes have a summary line and bullets
   (scripts/changelog_check.py), no version that never shipped still has a
   section of its own, and no docs page has a next-release note.
2. Work out the version the way a beta does (scripts/beta_version.py): the
   newest tag plus one, or YYYY.M.0 in a new month.
3. Open "Release prep: vX.Y.Z" into dev, which moves the lines in changelog/,
   and any under `## Unreleased`, to `## vX.Y.Z` in CHANGELOG.md, sets
   `version` in firmware/gameday-common.yaml and deletes the changelog files
   it moved and the beta-tests files that already shipped, wait for its checks
   and merge it.
4. Open "Promote dev to beta for vX.Y.Z", with what to test on the beta
   (scripts/beta_tests.py) in its description. The promotion is never merged
   here: it merges on the repo owner's go, once its checks are green.

Run it again after a failure: a step already done (the prep merged, the
promotion open) is skipped. Needs git and gh signed in with push rights.
"""

import argparse
import datetime
import re
import subprocess
import sys
import tempfile
import time
import zoneinfo
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import beta_tests  # noqa: E402
import beta_version  # noqa: E402
import changelog_check  # noqa: E402

REPO = "gameday-scoreboard/gameday-scoreboard"
YAML = "firmware/gameday-common.yaml"
VERSION_LINE = re.compile(r'^(  version: ")([^"]*)(")$', re.M)
NOTE = "Coming in the next release"
DEV = "origin/dev"  # --dev-ref swaps it for a dry run against an older dev


def run(*cmd, cwd=ROOT, capture=True):
    r = subprocess.run(cmd, cwd=cwd, check=True, text=True, encoding="utf-8",
                       capture_output=capture)
    return r.stdout.strip() if capture else ""


def show(ref, path):
    return run("git", "show", f"{ref}:{path}")


def rename_unreleased(text, version):
    """CHANGELOG text with `## Unreleased` renamed to `## v<version>`."""
    new, n = re.subn(r"^## Unreleased[ \t]*$", f"## v{version}", text, count=1, flags=re.M)
    if n != 1:
        raise SystemExit("There's nothing in changelog/ or under '## Unreleased' to release.")
    return new


def set_version(text, version):
    new, n = VERSION_LINE.subn(lambda m: m.group(1) + version + m.group(3), text, count=1)
    if n != 1:
        raise SystemExit(f"No version line in {YAML}.")
    return new


def yaml_version(text):
    m = VERSION_LINE.search(text)
    if not m:
        raise SystemExit(f"No version line in {YAML}.")
    return m.group(2)


def left_behind(changelog, tags):
    """Version sections above the newest released one: each was prepped and never
    tagged. The release publishes only its own section, so nothing in these would
    reach the GitHub release or the update summary on a panel."""
    out = []
    for heading in changelog_check.sections(changelog):
        if heading in tags:
            break
        if heading.startswith("v"):
            out.append(heading)
    return out


def problems_on(raw, files, note_hits, tags):
    """What stops origin/dev from being released as it stands: CHANGELOG.md, {path: text}
    from changelog/, next-release notes in the docs. tags: the release tags."""
    problems = changelog_check.check(raw, files)
    changelog = changelog_check.fold(raw, files)
    for heading in left_behind(changelog, tags):
        problems.append(f"CHANGELOG.md still has '## {heading}', which was never released, so its lines would be in "
                        "no release's notes. Move them into a file in changelog/ and take the section out.")
    body = changelog_check.sections(changelog).get("Unreleased", "")
    if not any(l.startswith("- ") for l in body.splitlines()):
        problems.append("There's nothing in changelog/ or under '## Unreleased' to release.")
    for path in changelog_check.summaries(raw, files)[1]:
        problems.append(f"The summary line has no room for the one in {path}. Shorten one, or take out one that's smaller news.")
    for hit in note_hits:
        problems.append(f"A '{NOTE}' note is still in the docs: {hit}")
    return problems


def past_untagged(version, changelog):
    """The version to release when dev already has a `## v<version>` heading.

    The newest tag plus one names a version an earlier promotion already took to beta
    when that beta never reached main (v2026.11.4: on beta 11/15, never tagged). With
    new bullets under Unreleased since, those go out as the next patch, not under the
    old heading."""
    body = changelog_check.sections(changelog).get("Unreleased", "")
    if f"## v{version}" in changelog.splitlines() and any(l.startswith("- ") for l in body.splitlines()):
        y, m, p = (int(x) for x in version.split("."))
        return past_untagged(f"{y}.{m}.{p + 1}", changelog)
    return version


def section_text(changelog, heading):
    return changelog_check.sections(changelog).get(heading, "").strip()


def find_pr(base, head):
    out = run("gh", "pr", "list", "-R", REPO, "--base", base, "--head", head,
              "--state", "open", "--json", "number", "--jq", ".[0].number // empty")
    return out or None


def prep_body(version):
    """The release prep PR's description. It passes the PR checks in
    docs-check.yml: the no-docs line, the Not tested line and the no beta
    test line (scripts/pr_check.py)."""
    return (f"Names the release on dev: the lines in changelog/ move to `## v{version}` in CHANGELOG.md "
            f"and `version` in {YAML} is `{version}`. Made by scripts/promote.py.\n\n"
            "No owner-visible change, no docs: the release's notes and docs went in with each change.\n\n"
            "Not tested: nothing new, it only moves the release's lines and sets the version; "
            "each change was tested in its own PR.\n\n"
            "No beta test: each change brought its own.\n")


def prep(version, dry_run):
    branch = f"release-{version}-prep"
    if dry_run:
        print(f"Would open 'Release prep: v{version}' into dev from {branch}, wait for its checks and merge it.")
        return None
    with tempfile.TemporaryDirectory() as tmp:
        wt = Path(tmp) / "prep"
        run("git", "worktree", "add", "-B", branch, str(wt), DEV)
        try:
            cl = wt / "CHANGELOG.md"
            lines = changelog_check.files_here(wt)
            text = changelog_check.fold(cl.read_text(encoding="utf-8"), lines)
            cl.write_text(rename_unreleased(text, version), encoding="utf-8", newline="\n")
            y = wt / YAML
            y.write_text(set_version(y.read_text(encoding="utf-8"), version), encoding="utf-8", newline="\n")
            run("git", "add", "CHANGELOG.md", YAML, cwd=wt)
            done = [*lines, *beta_tests.shipped(DEV)]
            if done:
                run("git", "rm", "-q", "--", *done, cwd=wt)
            run("git", "commit", "-m", f"Release prep: v{version}", cwd=wt)
            run("git", "push", "-u", "origin", branch, cwd=wt)
        finally:
            run("git", "worktree", "remove", "--force", str(wt))
    url = run("gh", "pr", "create", "-R", REPO, "--base", "dev", "--head", branch,
              "--title", f"Release prep: v{version}", "--body", prep_body(version))
    number = url.rstrip("/").rsplit("/", 1)[1]
    print(f"Opened {url}; waiting for its checks.")
    # Checks take a few seconds to register; `gh pr checks` fails until one has.
    for _ in range(40):
        time.sleep(15)
        if run("gh", "pr", "view", number, "-R", REPO, "--json", "statusCheckRollup",
               "--jq", ".statusCheckRollup | length") not in ("", "0"):
            break
    run("gh", "pr", "checks", number, "-R", REPO, "--watch", "--fail-fast", "--interval", "30", capture=False)
    run("gh", "pr", "merge", number, "-R", REPO, "--squash")
    print(f"Merged the release prep, #{number}.")
    run("git", "fetch", "origin", "--quiet")
    return number


def with_new_tests(body, tests):
    """The open promotion's description with the lines dev gained since, or None when it has them all."""
    have = {line[6:].strip() for line in body.splitlines() if line.startswith("- [")}
    new = beta_tests.markdown([t for t in tests if t["text"] not in have])
    return f"{body.rstrip()}\n\n## Added to this beta since\n\n{new}\n" if new else None


def promote(version, prep_number, dry_run):
    existing = find_pr("beta", "dev")
    if existing:
        print(f"The promotion is already open: #{existing}.")
        body = with_new_tests(run("gh", "pr", "view", existing, "-R", REPO, "--json", "body", "--jq", ".body"),
                              beta_tests.unreleased(DEV))
        if body and not dry_run:
            run("gh", "pr", "edit", existing, "-R", REPO, "--body", body)
        if body:
            print("Its description " + ("would gain" if dry_run else "gained") + " the new lines to test.")
        return
    changelog = changelog_check.fold(show(DEV, "CHANGELOG.md"), changelog_check.files_at(DEV))
    notes = section_text(changelog, f"v{version}")
    if dry_run and not notes:  # the prep that renames the heading hasn't run
        notes = section_text(changelog, "Unreleased")
    prep_line = f", with the release prep (#{prep_number})" if prep_number else ""
    tests = beta_tests.markdown(beta_tests.unreleased(DEV))
    tests = f"## What to test on this beta\n\n{tests}\n\n" if tests else ""
    body = (f"Promotes dev to beta for v{version}{prep_line}.\n\n{notes}\n\n{tests}"
            "Tested: dev's checks are green at the release prep. The beta's hardware sign-off follows this promotion.\n")
    if dry_run:
        print(f"Would open 'Promote dev to beta for v{version}' with this description:\n\n{body}")
        return
    url = run("gh", "pr", "create", "-R", REPO, "--base", "beta", "--head", "dev",
              "--title", f"Promote dev to beta for v{version}", "--body", body)
    print(f"Opened {url}. It merges on the repo owner's go once its checks are green.")


def selftest():
    cl = "# Changelog\n\n## Unreleased\n\nS.\n\n### ✨ New\n\n- 🏒 x\n\n## v2026.11.1\n\nOld.\n"
    out = rename_unreleased(cl, "2026.11.2")
    assert "## v2026.11.2\n\nS." in out and "## Unreleased" not in out
    try:
        rename_unreleased("# Changelog\n\n## v2026.11.1\n", "2026.11.2")
        raise AssertionError("released with no Unreleased section")
    except SystemExit:
        pass
    y = 'substitutions:\n  name: x\n  version: "2026.11.1"\n  comment: "v${version}"\n'
    assert yaml_version(y) == "2026.11.1"
    assert yaml_version(set_version(y, "2026.11.2")) == "2026.11.2"
    assert 'comment: "v${version}"' in set_version(y, "2026.11.2")
    tags = ["v2026.11.1", "v2026.11.0"]
    assert problems_on(cl, {}, [], tags) == []
    golf = {"changelog/golf.md": "- new: ⛳ Golf\n"}
    assert problems_on(cl, golf, [], tags) == [] and problems_on(cl, {"changelog/golf.md": "Golf\n"}, [], tags)
    moved = rename_unreleased(changelog_check.fold(cl, golf), "2026.11.2")
    assert "## v2026.11.2\n\nS.\n\n### ✨ New\n\n- 🏒 x\n- ⛳ Golf\n\n## v2026.11.1" in moved, moved
    assert any("nothing" in p for p in problems_on("# Changelog\n\n## Unreleased\n\n## v1.0.0\n", {}, [], ["v1.0.0"]))
    assert any(NOTE in p for p in problems_on(cl, {}, ["docs/x.md:3"], tags))
    # Two PRs whose summaries fit alone and not together: the release waits for someone to pick.
    two = {f"changelog/{n}.md": f"- summary: {n * 150}.\n- new: ⛳ Golf\n" for n in "ab"}
    assert any("no room for the one in changelog/b.md" in p for p in problems_on(cl, two, [], tags))
    # v2026.11.2 went to beta and was never tagged: its section can't stay behind.
    beta = "## v2026.11.2\n\nB.\n\n### ⚠️ Heads up\n\n- 🔑 y\n\n"
    behind = problems_on(cl.replace("## v2026.11.1", beta + "## v2026.11.1"), {}, [], tags)
    assert len(behind) == 1 and "'## v2026.11.2'" in behind[0], behind
    folded = cl.replace("### ✨ New", "### ⚠️ Heads up\n\n- 🔑 y\n\n### ✨ New")
    assert problems_on(folded, {}, [], tags) == []
    # Only sections above the newest release count: an old one nobody tagged is history.
    assert problems_on(cl + "\n## v2026.10.9\n\nOlder.\n", {}, [], tags) == []
    assert section_text(out, "v2026.11.2").startswith("S.")
    # v2026.11.2 on beta and untagged, more under Unreleased since: the next is .3.
    assert past_untagged("2026.11.2", cl.replace("## v2026.11.1", "## v2026.11.2")) == "2026.11.3"
    assert past_untagged("2026.11.2", cl) == "2026.11.2"
    assert past_untagged("2026.11.2", "# Changelog\n\n## Unreleased\n\n## v2026.11.2\n\nS.\n") == "2026.11.2"
    a, b = ({"who": "try", "run": None, "text": f"Pick team {n}. Its next game shows."} for n in "ab")
    assert with_new_tests(f"x\n- [x] {a['text']}\n", [a]) is None
    more = with_new_tests(f"x\n- [x] {a['text']}\n", [a, b])
    longer = with_new_tests(f"- [ ] {a['text']} So does its score.\n", [a])
    assert longer and longer.endswith(f"- [ ] {a['text']}\n"), longer
    assert "- [x] Pick team a" in more and more.count("Pick team a") == 1 and "- [ ] Pick team b" in more, more
    print("selftest ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--dev-ref", help="with --dry-run: check this commit in place of origin/dev")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args()
    if args.selftest:
        selftest()
        return 0
    if args.dev_ref:
        if not args.dry_run:
            ap.error("--dev-ref only goes with --dry-run")
        global DEV
        DEV = args.dev_ref
    run("git", "fetch", "origin", "--tags", "--quiet")
    raw, files = show(DEV, "CHANGELOG.md"), changelog_check.files_at(DEV)
    changelog = changelog_check.fold(raw, files)
    yaml_v = yaml_version(show(DEV, YAML))
    tags = beta_version.remote_tags()
    now = datetime.datetime.now(zoneinfo.ZoneInfo("America/Chicago"))
    version = past_untagged("%d.%d.%d" % beta_version.next_version(tags, yaml_v, now.year, now.month), changelog)

    prep_number = None
    if f"## v{version}" in changelog.splitlines() and yaml_v == version:
        print(f"dev already names v{version}, so there's no release prep to do.")
    else:
        hits = subprocess.run(["git", "grep", "-n", NOTE, DEV, "--", "docs/wiki/src"],
                              cwd=ROOT, text=True, encoding="utf-8", capture_output=True).stdout.splitlines()
        problems = problems_on(raw, files, hits, tags)
        if problems:
            for p in problems:
                print(f"error: {p}")
            print("Fix these on dev first; dev isn't ready to release.")
            return 1
        print(f"dev is ready to release as v{version}.")
        prep_number = prep(version, args.dry_run)
    promote(version, prep_number, args.dry_run)
    return 0


if __name__ == "__main__":
    sys.exit(main())
