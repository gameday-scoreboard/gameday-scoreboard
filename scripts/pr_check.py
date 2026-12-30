#!/usr/bin/env python3
"""The rules a pull request has to meet, in one place.

CI's "Branch rules", "Docs updated", "Changelog ready to release", "Says
what wasn't tested" and "Says what to test on beta" jobs run the rules below by name, and the same command
runs them all before a PR is opened, so what passes here passes there:

    python3 scripts/pr_check.py --body-file pr.md            every rule, into dev
    python3 scripts/pr_check.py                              before there is a description
    python3 scripts/pr_check.py docs changelog --body-file pr.md
    python3 scripts/pr_check.py --docs-only --base HEAD^1    "true" when no firmware build is needed
    python3 scripts/pr_check.py --selftest

It judges the merge of --head into --base, as GitHub does, from git's own
objects: uncommitted changes don't count. Labels, the description and the
rest can come from the environment (BODY, LABELS separated by |, OPENED,
HEAD_REPO), which is how the workflows pass text they don't control.

Exit code: 0 passes, 1 a rule fails, 2 it couldn't run.
"""

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import beta_tests  # noqa: E402
import changelog_check  # noqa: E402
import docs_coverage  # noqa: E402
import memory_lint  # noqa: E402
import not_tested_check  # noqa: E402
import showing_check  # noqa: E402

# The head branch's name stays in the merge commit for good, and this repo is
# public, so a branch is named after the change, not a ticket in a private
# tracker.
TICKET = re.compile(r"(^|[/_.-])card-[0-9]", re.I)

# A coding tool's own branch names (claude/project-thread-1a2b3c) say which
# tool made the change, not what it does.
TOOL_NAME = re.compile(r"^claude/", re.I)

# Work lands in dev, beta only takes dev, and main only takes beta.
PROMOTED_FROM = {"beta": "dev", "main": "beta"}

# Handoffs, session notes, plans, reviews and specs are kept privately.
PRIVATE = re.compile(r"(^|/)([^/]*HANDOFF[^/]*|[^/]*SESSION[^/]*|CLAUDE\.local)\.md$"
                     r"|(^|/)(plans|reviews|specs|notes)/|^docs/superpowers/", re.I)

# main and release tags build only on a final ESPHome, like 2026.10.0.
WORKFLOW = ".github/workflows/build.yml"
PIN = re.compile(r'^  ESPHOME_VERSION: "(.*)"$', re.M)
FINAL = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+")

# A PR into dev that changes nothing else skips the firmware builds.
DOCS_ONLY = re.compile(r"^(docs|beta-tests|changelog)/|^[^/]+\.md$")


def docs_only(changed, reads=""):
    """Whether only docs changed, and none of them in `reads`, a folder the
    job's own tests read ("docs/site/")."""
    return all(DOCS_ONLY.search(p) and not (reads and p.startswith(reads)) for p in changed)


# What counts as a firmware change. The generated web bundles don't.
FIRMWARE = re.compile(r"^(firmware|components)/")
GENERATED = re.compile(r"^firmware/web/(bundle|bundle-demo)\.js$")
DOCS_PAGE = re.compile(r"^docs/wiki/src/content/docs/")
NEXT_RELEASE = "Coming in the next release"


def reason_line(words):
    """A description line `<words>: <why>`. It may be a bullet, and the reason
    is four characters or more, not the template's <why>."""
    return re.compile(rf"^[ \t]*(?:[-*][ \t]+)?(?:{words}):[ \t]*[^\s<].{{3,}}$", re.I | re.M)


NO_DOCS = reason_line("no owner-visible change, no docs")
NO_CHANGELOG = reason_line("no owner-visible change, no docs|no changelog line")
NO_BETA_TEST = reason_line("no beta test")


class CantRun(Exception):
    pass


class Bad(Exception):
    """The rule fails; args are the problems, one message each."""


class DoesNotApply(Exception):
    pass


class Missing(Exception):
    """What could be checked passes, and the rest needs something not given."""


def git(*args, stdin=None, check=True):
    r = subprocess.run(["git", *args], input=stdin, capture_output=True)
    if check and r.returncode:
        raise CantRun(f"git {' '.join(args)} failed: {r.stderr.decode('utf-8', 'replace').strip()}")
    return r


def text(*args):
    return git(*args).stdout.decode("utf-8")


class PR:
    def __init__(self, base, head, base_name, head_name, body=None, labels=(), opened="", other_repo=""):
        self.base, self.base_name, self.head_name = base, base_name, head_name
        self.body = None if body is None else body.replace("\r\n", "\n").replace("\r", "\n")
        self.labels, self.opened, self.other_repo = set(labels), opened, other_repo
        r = git("merge-tree", "--write-tree", base, head, check=False)
        if r.returncode == 1:
            raise Bad(f"{head_name} conflicts with {base_name}, and GitHub runs no checks until it merges. "
                      f"Bring it up to date with {base_name} first.")
        if r.returncode:
            raise CantRun("git merge-tree failed (it needs git 2.38 or newer and both commits' history): "
                          + r.stderr.decode("utf-8", "replace").strip())
        self.tree = r.stdout.decode().split()[0]
        # Without rename detection a moved file counts at its old path too.
        self.changed = [p for p in text("diff", "--name-only", "--no-renames", "-z", base, self.tree).split("\0") if p]
        self.firmware = [p for p in self.changed if FIRMWARE.match(p) and not GENERATED.match(p)]

    def files(self, *paths, ref=None):
        return [p for p in text("ls-tree", "-r", "--full-tree", "--name-only", "-z", ref or self.tree, "--", *paths)
                .split("\0") if p]

    def read(self, paths, ref=None):
        """{path: text} for files in the merge, or in ref."""
        ask = "".join(f"{ref or self.tree}:{p}\n" for p in paths).encode()
        out, at, found = git("cat-file", "--batch", stdin=ask).stdout, 0, {}
        for p in paths:
            end = out.index(b"\n", at)
            head = out[at:end].split()
            if head[-1] == b"missing":
                raise CantRun(f"{p} isn't in {ref or 'the merge'}.")
            at = end + 1 + int(head[-1])
            found[p] = out[end + 1:at].decode("utf-8")
            at += 1
        return found

    def need_body(self, said):
        if self.body is None:
            raise Missing(f"{said} The rest needs the PR description.")

    def into_dev(self):
        if self.base_name != "dev":
            raise DoesNotApply("Only for PRs into dev.")


# --- The rules. Each returns what it found when it passes. ---------------------

def branch_name(pr):
    if TICKET.search(pr.head_name):
        raise Bad(f"The branch {pr.head_name} names a ticket. Push the change to a branch named after it, "
                  "like espn-gzip, and open the PR from there.")
    if TOOL_NAME.search(pr.head_name):
        raise Bad(f"The branch {pr.head_name} is named by the tool that made it. Push the change to a branch "
                  "named after it, like espn-gzip, and open the PR from there.")
    return pr.head_name


def promotion(pr):
    want = PROMOTED_FROM.get(pr.base_name)
    if not want:
        raise DoesNotApply("Only for PRs into beta and main.")
    if pr.head_name != want or pr.other_repo:
        come_from = f"{pr.other_repo}:{pr.head_name}" if pr.other_repo else pr.head_name
        raise Bad(f"{pr.base_name} only takes PRs from {want} (this one is from {come_from}). "
                  f"Target {want if pr.base_name == 'main' else 'dev'} instead.")
    return f"{pr.base_name} from {want}."


def private_notes(pr):
    found = [p for p in pr.files() if PRIVATE.search(p)]
    if found:
        raise Bad(*(f"{p}: private notes don't belong in this public repo. Remove the file." for p in found))
    return "None in the repo."


def esphome_final(pr):
    if pr.base_name != "main":
        raise DoesNotApply("Only for main and release tags.")
    m = PIN.search(pr.read([WORKFLOW])[WORKFLOW])
    if not m:
        raise CantRun(f"No ESPHOME_VERSION in {WORKFLOW}.")
    if FINAL.fullmatch(m.group(1)):
        return f"ESPHome {m.group(1)} is a final release."
    if "esphome-beta-ok" in pr.labels:
        return f"ESPHome {m.group(1)} is a beta, taken: the PR has the esphome-beta-ok label."
    raise Bad(f"ESPHOME_VERSION is {m.group(1)}, a beta. main and release tags build only on a final ESPHome "
              "release: move the pin to a final release on dev, then promote again. To ship this beta anyway, "
              "the maintainer adds the esphome-beta-ok label to the promotion PR and re-runs this job.")


def showing(pr):
    pr.into_dev()

    def options(ref):
        yaml = [p for p in pr.files("firmware", ref=ref) if p.endswith(".yaml")]
        return showing_check.options(pr.read(yaml, ref=ref).values())

    added = sorted(options(pr.tree) - options(pr.base))
    if not added:
        return "Adds no Showing option."
    if "showing-ok" in pr.labels:
        return f"Showing adds {', '.join(added)}, taken: the PR has the showing-ok label."
    raise Bad(f"Showing adds {', '.join(added)}. Showing is for screens; a sport or an event goes under Favorites "
              "or Live games and the Scoreboard draws it. If this one belongs in Showing, the repo owner adds the "
              "showing-ok label and re-runs this job.")


def docs_named(pr):
    pr.into_dev()
    dc = docs_coverage
    pages = [p for p in pr.files(dc.PAGES) if p.endswith((".md", ".mdx"))]
    # No allowlist is an empty one, as docs_coverage.py reads a checkout.
    allow = pr.files(dc.ALLOW)
    got = pr.read([dc.APP_JS, dc.SET_KEYS, *allow, *pages])
    problems = dc.problems(got[dc.APP_JS], json.loads(got[dc.SET_KEYS]),
                           {p[len(dc.PAGES) + 1:]: got[p] for p in pages},
                           json.loads(got[dc.ALLOW]) if allow else {})
    if problems:
        raise Bad(*problems)
    return "Every device page row and set key is on a page, or allowlisted with a reason."


def docs(pr):
    pr.into_dev()
    diff = text("diff", "-U0", pr.base, pr.tree, "--", "docs/wiki/src")
    if any(NEXT_RELEASE in line for line in diff.splitlines() if re.match(r"\+[^+]", line)):
        raise Bad(f"This PR adds a '{NEXT_RELEASE}' note. The docs publish from main with the release, so write the "
                  "new behavior in the page plainly and drop the note. A phone app feature that waits for an app "
                  "update uses ':::note[Coming in the next app update]'.")
    if not pr.firmware:
        return "No firmware or component change, so no docs change is needed."
    if any(DOCS_PAGE.match(p) for p in pr.changed):
        return "This PR also changes the docs."
    if "docs: not needed" in pr.labels:
        return "Labeled 'docs: not needed'."
    pr.need_body("It changes the firmware and no docs page.")
    line = NO_DOCS.search(pr.body)
    if line:
        return f"The description says: {line.group(0).strip()}"
    raise Bad("This PR changes the firmware but not the docs. Add or update a page under "
              "docs/wiki/src/content/docs/, or, if nothing an owner or DIY builder can see changed, add a line to "
              "the PR description: 'No owner-visible change, no docs: <why>'.")


def changelog(pr):
    pr.into_dev()
    cl, name = changelog_check, "CHANGELOG.md"

    def unreleased(ref):
        return pr.read([name], ref=ref)[name], pr.read([p for p in pr.files(cl.FOLDER, ref=ref) if cl.FILE.match(p)], ref=ref)

    (raw, files), (raw_was, files_was) = unreleased(pr.tree), unreleased(pr.base)
    now, was = cl.fold(raw, files), cl.fold(raw_was, files_was)
    line = NO_CHANGELOG.search(pr.body or "")
    owes = bool(pr.firmware) and not line and pr.body is not None
    # Lines dev already has can lack a summary, when one merged right after a release prep. Only a PR
    # that changes the lines is told, so the others don't all go red.
    problems = cl.check(raw, files) if (raw, files) != (raw_was, files_was) else []
    problems += cl.check_against(was, now, owes, cl.release_tags())
    problems += [f"{p} is never read: put one .md file in {cl.FOLDER}/ itself, with a dash for a slash in the branch name."
                 for p in pr.files(cl.FOLDER) if p in pr.changed and p not in files and p != f"{cl.FOLDER}/README.md"]
    # One left out before this PR isn't its problem, unless it edits that file.
    left_was = cl.summaries(raw_was, files_was)[1]
    problems += [f"There's no room for the summary in {p}: with the ones before it, it's over {cl.SUMMARY_MAX} characters. "
                 "Shorten one, or take out one that's smaller news."
                 for p in cl.summaries(raw, files)[1] if p in pr.changed or p not in left_was]
    here, there = (cl.bullets(cl.sections(t).get("Unreleased", "")) for t in (raw, raw_was))
    if not cl.predates(pr.opened) and set(here) - set(there):
        problems.append(f"This PR's line is in {name}, where it clashes with other PRs' lines. Move it to {cl.FOLDER}/.")
    if problems:
        raise Bad(*problems, f"This PR's line goes in {cl.FOLDER}/<branch>.md, like '- new: <emoji> <what changed>' "
                  f"({cl.FOLDER}/README.md). If owners won't notice it, add a line to the PR description: "
                  "'No changelog line: <why>'.")
    if pr.firmware and cl.check_against(was, now, True, cl.release_tags()):
        pr.need_body("The changelog is in shape, with no line for this firmware change.")
        return f"The description says: {line.group(0).strip()}"
    return "The unreleased changes are ready to release as they stand."


def not_tested(pr):
    pr.into_dev()
    nt = not_tested_check
    if nt.predates(pr.opened):
        return f"Opened {pr.opened}, before the rule began."
    if not nt.checked_paths(pr.changed):
        return "No change under firmware/, components/ or tests/."
    pr.need_body("It changes firmware/, components/ or tests/.")
    if nt.answer(pr.body):
        return f"Not tested: {nt.answer(pr.body)}"
    near = nt.ANY.findall(nt.clean(pr.body))
    raise Bad(*(f"Not an answer yet: {n.strip()}" for n in near), nt.ERROR)


def beta_test(pr):
    pr.into_dev()
    bt = beta_tests
    here = pr.read([p for p in pr.files(bt.FOLDER) if bt.FILE.match(p) and p in pr.changed])
    unread = [p for p in pr.files(bt.FOLDER) if p in pr.changed and p not in here and p != f"{bt.FOLDER}/README.md"]
    problems = bt.problems(here) + [f"{p} is never read: put one .md file in {bt.FOLDER}/ itself, with a dash for "
                                    "a slash in the branch name." for p in unread]
    if problems:
        raise Bad(*problems, f"{bt.FOLDER}/README.md has the format.")
    before = pr.read([p for p in here if p in pr.files(bt.FOLDER, ref=pr.base)], pr.base)
    if bt.added(here, before):
        return f"{', '.join(here)} says what to test."
    if not pr.firmware:
        return "No firmware or component change."
    if bt.predates(pr.opened):
        return f"Opened {pr.opened}, before the rule began."
    pr.need_body("It changes the firmware and adds nothing to test on beta.")
    line = NO_BETA_TEST.search(pr.body)
    if line:
        return f"The description says: {line.group(0).strip()}"
    raise Bad(f"This PR changes the firmware but doesn't say what to test on the beta. Add {bt.FOLDER}/<branch>.md "
              "with a line like '- try: <what to do and what should happen>', or '- bench: ...' for what only our "
              f"test panels can check ({bt.FOLDER}/README.md). If the beta can't show it, add a line to the PR "
              "description: 'No beta test: <why>'.")


def memory(pr):
    pr.into_dev()
    ml = memory_lint

    def sources(ref):
        return pr.read([p for p in pr.files(*ml.FOLDERS, ref=ref) if p.endswith(ml.SUFFIXES)], ref=ref)

    problems = ml.problems(sources(pr.tree), sources(pr.base))
    if problems:
        raise Bad(*problems, "AGENTS.md, Memory in C++, has the rules. A line that needs one of these says why in a "
                  "comment at its end or above it: '// memory-ok: <why>'.")
    return "None of the patterns AGENTS.md rules out, and no more sscanf than before."


RULES = {
    "branch-name": ("Branch names say what the change is", branch_name),
    "promotion": ("PRs into beta come from dev, PRs into main from beta", promotion),
    "private-notes": ("No private notes", private_notes),
    "esphome-final": ("main builds on a final ESPHome", esphome_final),
    "showing": ("Showing gets the owner's OK", showing),
    "docs-named": ("Every row and set key is named on a page", docs_named),
    "docs": ("Docs updated with the firmware", docs),
    "changelog": ("Changelog ready to release", changelog),
    "not-tested": ("Says what wasn't tested", not_tested),
    "beta-test": ("Says what to test on beta", beta_test),
    "memory": ("Memory rules for C++", memory),
}


def other_repo(env):
    """The repo a PR comes from, or "" when it is this one. HEAD_REPO unset is
    a run on someone's own checkout. Set but empty is what GitHub sends when
    the PR's fork was deleted, and that is never this repo."""
    if "HEAD_REPO" not in env:
        return ""
    head = env["HEAD_REPO"]
    if head and head == env.get("GITHUB_REPOSITORY"):
        return ""
    return head or "a deleted fork"


def branch_of(ref):
    """The branch a ref names, without its remote: upstream/dev is dev. A ref
    that isn't a branch (HEAD^1, a commit) stays as given."""
    full = git("rev-parse", "--symbolic-full-name", ref, check=False).stdout.decode().strip()
    if full.startswith("refs/heads/"):
        return full.removeprefix("refs/heads/")
    if full.startswith("refs/remotes/"):
        rest = full.removeprefix("refs/remotes/")
        # A remote's name may hold a slash, so match the remotes there are.
        for remote in sorted(text("remote").split(), key=len, reverse=True):
            if rest.startswith(remote + "/"):
                return rest.removeprefix(remote + "/")
        return rest.split("/", 1)[-1]
    return ref


def report(tag, title, *lines):
    print(f"{tag}  {title}")
    for line in lines:
        # An annotation is one line; GitHub reads %0A as a line break.
        print("::error::" + line.replace("%", "%25").replace("\n", "%0A")
              if tag == "FAIL" and "GITHUB_ACTIONS" in os.environ else f"      {line}")


def run(names, make_pr):
    """Exit code for the rules named, or for all of them when names is empty.
    A rule asked for by name has to be answered: one that lacks the
    description it needs is an error, not a pass."""
    try:
        pr = make_pr()
    except Bad as e:
        report("FAIL", "Merges cleanly", *e.args)
        return 1
    failed = unanswered = 0
    for name in names or RULES:
        title, rule = RULES[name]
        try:
            report("PASS", title, rule(pr))
        except DoesNotApply as e:
            report("SKIP", title, str(e))
        except Missing as e:
            unanswered += bool(names)
            report("SKIP", title, str(e))
        except Bad as e:
            failed += 1
            report("FAIL", title, *e.args)
    return 1 if failed else 2 if unanswered else 0


# --- Selftest ----------------------------------------------------------------

def selftest():
    import promote
    for b in ("card-123-ha-log-noise", "fix/card-7", "Card-12", "fix/CARD-7-gzip"):
        assert TICKET.search(b), b
    for b in ("dev", "espn-gzip", "scorecard-2x", "power-cut-boot", "Scorecard-2x"):
        assert not TICKET.search(b), b
    for b in ("claude/project-thread-1a2b3c", "claude/espn-gzip", "Claude/x"):
        assert TOOL_NAME.search(b), b
    for b in ("dev", "beta", "espn-gzip", "claude-md-rules", "docs/claude/setup"):
        assert not TOOL_NAME.search(b), b
    for f in ("firmware-HANDOFF.md", "HANDOFF.md", "SESSION-2026-10-14.md", "CLAUDE.local.md",
              "firmware/CLAUDE.local.md", "plans/x.md", "reviews/x.md", "specs/x.md", "notes/x.md",
              "docs/plans/x.md", "docs/superpowers/x.md", "handoff.md", "session-notes.md", "docs/Reviews/x.md"):
        assert PRIVATE.search(f), f
    for f in ("CLAUDE.md", "README.md", "docs/release-notes.md", "firmware/plans.yaml", "specs.md"):
        assert not PRIVATE.search(f), f
    for v in ("2026.10.0", "2026.9.12"):
        assert FINAL.fullmatch(v), v
    for v in ("2026.10.0b3", "2026.10.0-dev", "beta", "latest", ""):
        assert not FINAL.fullmatch(v), v
    for f in ("docs/wiki/x.md", "docs/site/index.html", "beta-tests/x.md", "changelog/x.md", "README.md", "CHANGELOG.md"):
        assert DOCS_ONLY.search(f), f
    for f in ("firmware/gameday.yaml", "components/gameday/x.h", WORKFLOW, "scripts/x.py", "firmware/README.md"):
        assert not DOCS_ONLY.search(f), f
    site, page = "docs/site/index.html", "docs/wiki/x.md"
    assert docs_only([site, page]) and docs_only([page], "docs/site/")
    assert not docs_only([page, site], "docs/site/") and not docs_only([page, "scripts/x.py"])
    assert NO_DOCS.search("x\n- No owner-visible change, no docs: test fixtures only\n")
    assert NO_DOCS.search("* no OWNER-visible change, no docs:refactor")
    for body in ("No owner-visible change, no docs: <why>", "No owner-visible change, no docs:\nfixtures only",
                 "so No owner-visible change, no docs: fixtures", "No changelog line: too small to list"):
        assert not NO_DOCS.search(body), body
    assert NO_CHANGELOG.search("No changelog line: too small to list")
    assert NO_CHANGELOG.search("No owner-visible change, no docs: refactor only")
    assert not NO_CHANGELOG.search("- No changelog line: n/a")
    here_repo = {"GITHUB_REPOSITORY": "gameday-scoreboard/gameday-scoreboard"}
    for env, want in (({}, ""), (here_repo, ""),
                      ({**here_repo, "HEAD_REPO": "gameday-scoreboard/gameday-scoreboard"}, ""),
                      ({**here_repo, "HEAD_REPO": ""}, "a deleted fork"),
                      ({**here_repo, "HEAD_REPO": "someone/gameday-scoreboard"}, "someone/gameday-scoreboard"),
                      ({"HEAD_REPO": "someone/gameday-scoreboard"}, "someone/gameday-scoreboard")):
        assert other_repo(env) == want, (env, other_repo(env), want)

    dc = docs_coverage
    log = "# Changelog\n\n## Unreleased\n\nHockey.\n\n### ✨ New\n\n- 🏒 Hat tricks\n\n## v2026.12.0\n\nOld.\n"
    page = 'lvgl_page_manager:\n  pages:\n    - page: gd_x\n      friendly_name: "Clock"\n'
    OLD_TEST = "- try: Pick a team. Its next game shows.\n"
    start = {
        "beta-tests/old.md": OLD_TEST,
        WORKFLOW: 'env:\n  ESPHOME_VERSION: "2026.12.0b1"\n',
        "CHANGELOG.md": log,
        "firmware/pages/clock.yaml": page,
        "components/gameday/a.cpp": "int a;\n",
        dc.APP_JS: "<label>Night schedule</label>\n",
        dc.SET_KEYS: '["night"]\n',
        dc.ALLOW: '{"rows": {}, "keys": {}}\n',
        dc.PAGES + "/page.md": "The **Night schedule**, or `night`.\n",
    }
    code = {"components/gameday/a.cpp": "int a = 1;\n"}
    fw = {**code, "beta-tests/espn-gzip.md": "- bench: Free memory holds steady through a night of games.\n"}
    line = {"CHANGELOG.md": log.replace("Hat tricks\n", "Hat tricks\n- ⛳ Golf\n")}
    note = {"changelog/espn-gzip.md": "- new: ⛳ Golf\n"}
    late = {"opened": "2027-01-09T08:00:00Z"}
    doc = {dc.PAGES + "/page.md": start[dc.PAGES + "/page.md"] + "More.\n"}
    ok = "- Not tested: the Waveshare board\n"
    none = ok + "No owner-visible change, no docs: a refactor\n"
    beta_ok = {"labels": ["esphome-beta-ok"], "base_name": "main", "head_name": "beta"}
    # (what, files the branch writes, description, PR arguments, the rules that fail)
    cases = [
        ("a full PR", {**fw, **line, **doc}, ok, {}, []),
        ("a refactor", fw, none, {}, []),
        ("a refactor, CRLF", fw, none.replace("\n", "\r\n"), {}, []),
        ("nothing said", fw, "", {}, ["docs", "changelog", "not-tested"]),
        ("template lines left empty", fw, "- Not tested:\nNo changelog line: <why>\n", {},
         ["docs", "changelog", "not-tested"]),
        ("no changelog line", {**fw, **doc}, ok + "No changelog line: too small\n", {}, []),
        ("line in its own file", {**fw, **note, **doc}, ok, late, []),
        ("line in CHANGELOG.md, opened since the files", {**fw, **line, **doc}, ok, late, ["changelog"]),
        ("no line, opened since the files", {**fw, **doc}, ok, late, ["changelog"]),
        ("only a beta-tests file", {**fw, **doc}, ok, {}, ["changelog"]),
        ("changelog file out of shape", {**fw, "changelog/x.md": "- ⛳ Golf\n", **doc}, ok, {}, ["changelog"]),
        ("changelog file in a folder of its own", {**fw, "changelog/fix/x.md": note["changelog/espn-gzip.md"], **doc}, ok, {},
         ["changelog"]),
        ("a summary with no room", {**fw, "changelog/x.md": f"- summary: {'x' * 238}.\n- new: ⛳ Golf\n", **doc}, ok, {},
         ["changelog"]),
        ("a summary that pushes out another's", {**fw, **doc,
         "changelog/x.md": f"- summary: Important: {'x' * 225}.\n- new: ⛳ Golf\n"}, ok, {}, ["changelog"]),
        ("a line moved out of CHANGELOG.md", {**fw, **doc, "CHANGELOG.md": log.replace("- 🏒 Hat tricks\n", ""),
         "changelog/x.md": "- new: 🏒 Hat tricks, and assists\n"}, ok, late, []),
        ("docs label", {**fw, **line}, ok, {"labels": ["docs: not needed"]}, []),
        ("opened before the Not tested rule", fw, none.replace(ok, ""), {"opened": "2026-11-20T08:00:00Z"}, []),
        ("no beta test", code, none, {}, ["beta-test"]),
        ("no beta test, said why", code, none + "- No beta test: a comment\n", {}, []),
        ("no beta test, left as the template", code, none + "No beta test: <why>\n", {}, ["beta-test"]),
        ("no beta test, opened before the rule", code, none, {"opened": "2026-12-20T08:00:00Z"}, []),
        ("beta test out of shape", {**code, "beta-tests/x.md": "Try it.\n"}, none + "No beta test: a comment\n", {},
         ["beta-test"]),
        ("beta test out of shape, opened before the rule", {**code, "beta-tests/x.md": "Try it.\n"}, none,
         {"opened": "2026-12-20T08:00:00Z"}, ["beta-test"]),
        ("beta test in a folder of its own", {**code, "beta-tests/fix/x.md": fw["beta-tests/espn-gzip.md"]}, none,
         {"opened": "2026-12-20T08:00:00Z"}, ["beta-test"]),
        ("another PR's beta test touched, no new line", {**code, "beta-tests/old.md": OLD_TEST + "\n"}, none, {},
         ["beta-test"]),
        ("the release prep", {"firmware/gameday-common.yaml": "x\n"}, promote.prep_body("2026.12.3"), {}, []),
        ("docs only", doc, "", {}, []),
        ("web bundle only", {"firmware/web/bundle.js": "x\n"}, "", {}, []),
        ("next release note", {dc.PAGES + "/page.md": start[dc.PAGES + "/page.md"] + NEXT_RELEASE}, "", {}, ["docs"]),
        ("released section edited", {"CHANGELOG.md": log.replace("Old.", "New.")}, "", {}, ["changelog"]),
        ("undocumented set key", {dc.SET_KEYS: '["night", "big"]\n'}, ok, {}, ["docs-named"]),
        ("allowlist deleted", {dc.ALLOW: None}, ok, {}, []),
        ("private note", {"plans/x.md": "x\n"}, "", {}, ["private-notes"]),
        ("ticket branch", doc, "", {"head_name": "card-12-x"}, ["branch-name"]),
        ("tool-named branch", doc, "", {"head_name": "claude/project-thread-1a2b3c"}, ["branch-name"]),
        ("Showing option", {**fw, "firmware/pages/f1.yaml": page.replace("Clock", "F1")}, none, {}, ["showing"]),
        ("Showing option, OK'd", {**fw, "firmware/pages/f1.yaml": page.replace("Clock", "F1")}, none,
         {"labels": ["showing-ok"]}, []),
        ("a map", {**fw, "components/gameday/a.cpp": "std::map<int, int> a;\n"}, none, {}, ["memory"]),
        ("a map in a page's lambda", {**fw, "firmware/pages/clock.yaml": page + "# x\n- lambda: 'std::map<int, int> a;'\n"},
         none, {}, ["memory"]),
        ("a map, with its reason", {**fw, "components/gameday/a.cpp": "std::map<int, int> a;  // memory-ok: a test\n"},
         none, {}, []),
        ("one more sscanf", {**fw, "components/gameday/a.cpp": 'int a = sscanf(s, "%d", &n);\n'}, none, {}, ["memory"]),
        ("a map in a test", {"tests/a.cpp": "std::map<int, int> a;\n"}, ok, {}, []),
        ("conflict", {"base.txt": "branch\n"}, "", {}, ["conflict"]),
        ("dev into beta", fw, "", {"base_name": "beta", "head_name": "dev"}, []),
        ("feature into beta", fw, "", {"base_name": "beta"}, ["promotion"]),
        ("a fork's dev into beta", fw, "", {"base_name": "beta", "head_name": "dev", "other_repo": "a/b"}, ["promotion"]),
        ("a deleted fork's beta into main", fw, "",
         {**beta_ok, "other_repo": other_repo({**here_repo, "HEAD_REPO": ""})}, ["promotion"]),
        ("dev into main", fw, "", {"base_name": "main", "head_name": "dev"}, ["promotion", "esphome-final"]),
        ("beta into main, ESPHome beta", fw, "", {"base_name": "main", "head_name": "beta"}, ["esphome-final"]),
        ("beta into main, OK'd", fw, "", beta_ok, []),
    ]
    here = os.getcwd()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        try:
            os.chdir(tmp)

            def commit(files):
                for p, body in files.items():
                    if body is None:
                        Path(p).unlink()
                        continue
                    Path(p).parent.mkdir(parents=True, exist_ok=True)
                    Path(p).write_text(body, encoding="utf-8", newline="\n")
                git("add", "-A")
                git("-c", "user.name=t", "-c", "user.email=t@example.com", "commit", "-q", "--allow-empty", "-m", "x")
                return text("rev-parse", "HEAD").strip()

            git("init", "-q")
            git("config", "core.autocrlf", "false")
            fork = commit(start)
            git("tag", "v2026.12.0")
            # The base moves on after the branch leaves: its own changes aren't the PR's.
            base = commit({"base.txt": "base\n", "components/gameday/other.cpp": "int o;\n"})
            for what, files, body, args, want in cases:
                git("checkout", "-q", "--detach", fork)
                head = commit(files)
                args = {"base_name": "dev", "head_name": "espn-gzip", "opened": "2026-12-30T08:00:00Z", **args}
                got = []
                try:
                    pr = PR(base, head, body=body, **args)
                    for name, (_, rule) in RULES.items():
                        try:
                            rule(pr)
                        except DoesNotApply:
                            pass
                        except Bad:
                            got.append(name)
                except Bad:
                    got = ["conflict"]
                assert got == want, (what, got, want)
            # Two PRs that each add a line in a file merge clean, with both lines. In CHANGELOG.md they conflict.
            cl, lines = changelog_check, {"golf": "⛳ Golf", "dunks": "🏀 Dunks"}
            for own_files in (True, False):
                heads = []
                for branch, said in lines.items():
                    git("checkout", "-q", "--detach", fork)
                    heads.append(commit({f"{cl.FOLDER}/{branch}.md": f"- new: {said}\n"} if own_files else
                                        {"CHANGELOG.md": log.replace("Hat tricks\n", f"Hat tricks\n- {said}\n")}))
                merge = git("merge-tree", "--write-tree", *heads, check=False)
                assert merge.returncode == (0 if own_files else 1), (own_files, merge.stdout)
                if own_files:
                    tree = merge.stdout.decode().split()[0]
                    files = {p: text("show", f"{tree}:{p}") for p in (f"{cl.FOLDER}/{b}.md" for b in lines)}
                    both = cl.fold(text("show", f"{tree}:CHANGELOG.md"), files)
                    assert cl.check(log, files) == [] and "- 🏒 Hat tricks\n- 🏀 Dunks\n- ⛳ Golf\n" in both, both
            # dev has a line and no summary: that's for the next PR with a line to fix, not for every PR.
            git("checkout", "-q", "--detach", fork)
            bare = commit({"CHANGELOG.md": log.replace("## Unreleased\n\nHockey.\n\n### ✨ New\n\n- 🏒 Hat tricks\n\n", ""), **note})
            for files, fails in ((doc, False), ({"changelog/x.md": "- new: 🏀 Dunks\n"}, True),
                                 ({"changelog/x.md": "- summary: Dunks are here.\n- new: 🏀 Dunks\n"}, False)):
                git("checkout", "-q", "--detach", bare)
                try:
                    changelog(PR(bare, commit(files), "dev", "espn-gzip", body=""))
                    assert not fails, files
                except Bad as e:
                    assert fails and "no summary line yet" in e.args[0], (files, e.args)
            # From a subfolder, the whole tree still counts.
            git("checkout", "-q", "--detach", fork)
            head = commit({"plans/x.md": "x\n"})
            os.chdir("components")
            try:
                private_notes(PR(base, head, "dev", "espn-gzip"))
                raise AssertionError("private-notes missed plans/x.md from a subfolder")
            except Bad as e:
                assert "plans/x.md" in e.args[0], e.args
            finally:
                os.chdir(tmp)
            # --base names a branch, with or without its remote.
            git("update-ref", "refs/heads/dev", base)
            for remote in ("upstream", "my/fork"):
                git("remote", "add", remote, "https://example.com/x.git")
                git("update-ref", f"refs/remotes/{remote}/dev", base)
            for ref, want in (("dev", "dev"), ("upstream/dev", "dev"), ("my/fork/dev", "dev"),
                              ("origin/dev", "origin/dev"), (base, base), ("HEAD^1", "HEAD^1")):
                assert branch_of(ref) == want, (ref, branch_of(ref), want)
            # No description yet: what it needs one for is skipped, unless asked for by name.
            git("checkout", "-q", "--detach", fork)
            head = commit(code)
            quiet, sys.stdout = sys.stdout, open(os.devnull, "w", encoding="utf-8")
            try:
                codes = [run(names, lambda: PR(base, head, "dev", "espn-gzip"))
                         for names in ([], ["docs"], ["changelog"], ["not-tested"], ["beta-test"], ["private-notes"])]
            finally:
                sys.stdout.close()
                sys.stdout = quiet
            assert codes == [0, 2, 2, 2, 2, 0], codes
        finally:
            os.chdir(here)
    print("pr_check selftest ok")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("rules", nargs="*", metavar="rule", help="only these rules: " + ", ".join(RULES))
    ap.add_argument("--base", default="origin/dev", help="commit the PR merges into")
    ap.add_argument("--base-name", help="the base branch's name (default: --base without its remote, so upstream/dev is dev)")
    ap.add_argument("--head", default="HEAD", help="commit the PR is made of")
    ap.add_argument("--head-name", help="the head branch's name (default: the branch checked out)")
    ap.add_argument("--body-file", help="the PR description (default: BODY from the environment)")
    ap.add_argument("--label", action="append", default=[], help="a label the PR has")
    ap.add_argument("--docs-only", action="store_true", help="print true when the PR needs no firmware build")
    ap.add_argument("--reads", default="", metavar="FOLDER", help="with --docs-only: docs the job's tests read, like docs/site/")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args()
    # Windows' console encoding can't print an emoji from the changelog.
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    if args.selftest:
        selftest()
        return 0
    unknown = [r for r in args.rules if r not in RULES]
    if unknown:
        ap.error(f"no rule {', '.join(unknown)}; there are {', '.join(RULES)}")
    env = os.environ
    body = env.get("BODY")
    if args.body_file:
        body = Path(args.body_file).read_text(encoding="utf-8")
    labels = args.label + [x for x in env.get("LABELS", "").split("|") if x]

    def make_pr():
        return PR(args.base, args.head, args.base_name or branch_of(args.base),
                  args.head_name or text("rev-parse", "--abbrev-ref", args.head).strip(),
                  body, labels, env.get("OPENED", ""), other_repo(env))

    try:
        # Paths in the rules are from the top of the repo, wherever this runs.
        os.chdir(text("rev-parse", "--show-toplevel").strip())
        if args.docs_only:
            pr = make_pr()
            print("true" if pr.base_name == "dev" and docs_only(pr.changed, args.reads) else "false")
            return 0
        return run(args.rules, make_pr)
    except (Bad, CantRun, OSError) as e:
        # --docs-only's output is read into a variable, so its errors go where the log shows them.
        print(f"{'::error::' if 'GITHUB_ACTIONS' in env else ''}pr_check couldn't run: {e}",
              file=sys.stderr if args.docs_only else sys.stdout)
        return 2


if __name__ == "__main__":
    sys.exit(main())
