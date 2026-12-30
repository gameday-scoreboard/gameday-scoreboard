#!/usr/bin/env python3
"""Rehearse a release: run its steps from the workflow files, with nothing published.

  python3 scripts/rehearse_release.py <folder>   # <folder>/<variant>/, a Build's firmware-* artifacts
  python3 scripts/rehearse_release.py            # the same with small made-up images

Runs the Release notes and publish jobs of build.yml, then site.yml and
discord.yml, step by step in a copy of this checkout, as a tag of the version
in firmware/gameday-common.yaml. gh, curl and sleep are stand-ins that only
know a folder: the releases in it, the install site and the Discord channel.
The copy gets no token and no other address, and a gh command, web address or
action the stand-ins don't know fails the rehearsal instead of being passed on.

Not covered: GitHub's own upload and deploy of the site, its permissions,
tag.yml, the beta publish, and a panel installing the update.
"""

import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import changelog_check
import promote

ROOT = Path(__file__).resolve().parent.parent
REPO = "gameday-scoreboard/gameday-scoreboard"
SITE = "https://install.gameday-scoreboard.com/"
WEBHOOK = "https://discord.invalid/webhook"
SHA = "5ca1ab1e" * 5
VARIANTS = ("moonhub75", "waveshare")
NOW = "2999-01-01T00:30:00Z"  # when the rehearsed release goes out, in the first Build


def number(tag):
    m = re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)", tag)
    return tuple(map(int, m.groups())) if m else (0,)


GH_FLAGS = {"--repo", "--limit", "--exclude-drafts", "--exclude-pre-releases", "--json", "--jq", "--clobber", "--title",
            "--notes-file", "-p", "-D", "-O", "-f"}


# ---- gh, curl and sleep, as the steps see them. $REHEARSAL is the world's folder.

def fake_gh(world, a):
    releases = world / "releases"

    def opt(name):
        return a[a.index(name) + 1] if name in a else None

    def answer(data):
        out = json.dumps(data)
        if opt("--jq"):
            out = subprocess.run(["jq", "-rc", opt("--jq")], input=out, text=True, stdout=subprocess.PIPE, check=True).stdout
        print(out.rstrip("\n"))

    def info(tag):
        folder = releases / tag
        about = json.loads((folder / "about.json").read_text())
        return {"tagName": tag, **about, "assets": [{"name": f.name} for f in sorted((folder / "files").iterdir())]}

    def store(files):
        for f in files:
            shutil.copy(f, releases / tag / "files")

    if not os.environ.get("GH_TOKEN"):
        sys.exit("gh: set the GH_TOKEN environment variable")
    unknown = [x for x in a if re.match(r"--?[A-Za-z]", x) and x not in GH_FLAGS]
    if unknown:
        sys.exit(f"rehearse_release.py's gh doesn't know {unknown[0]} in: gh {' '.join(a)}")
    if (world / "gh-down").exists() and "beta-firmware" in a:
        sys.exit("HTTP 502: Bad Gateway")
    out = sorted((info(d.name) for d in releases.iterdir()), key=lambda r: number(r["tagName"]), reverse=True)
    if a[0] == "api":
        path = a[1].removeprefix(f"repos/{REPO}/").split("?")[0]
        statuses = world / "statuses.json"
        marks = json.loads(statuses.read_text()) if statuses.exists() else []
        if path == f"statuses/{SHA}":
            marks.append(dict(x.split("=", 1) for n, x in enumerate(a) if a[n - 1] == "-f"))
            statuses.write_text(json.dumps(marks))
            return answer(marks[-1])
        if "-f" not in a and path == f"commits/{SHA}/statuses":
            return answer(marks)
        if "-f" not in a and path == "contents/scripts":
            return answer([{"name": f.name} for f in Path("scripts").iterdir()])
        if "-f" not in a and path.startswith("releases/tags/"):
            r = info(path.rsplit("/", 1)[1])
            return answer({"tag_name": r["tagName"], "html_url": f"https://github.com/{REPO}/releases/tag/{r['tagName']}",
                           "published_at": r["publishedAt"], "body": r["body"]})
    elif a[:2] == ["release", "list"]:
        return answer([{k: r[k] for k in opt("--json").split(",")} for r in out if number(r["tagName"]) != (0,)])
    elif a[:2] == ["release", "view"]:
        tag = a[2] if not a[2].startswith("-") else out[0]["tagName"]
        if not (releases / tag).is_dir():
            sys.exit("release not found")
        return answer({k: info(tag)[k] for k in opt("--json").split(",")})
    elif a[0] == "release":
        tag, files = a[2], []
        for x in a[3:]:
            if x.startswith("-"):
                break
            files.append(x)
        folder = releases / tag
        if a[1] == "download":
            f = folder / "files" / opt("-p")
            if not f.is_file():
                sys.exit("no assets match the file pattern")
            shutil.copy(f, opt("-O") or Path(opt("-D"), f.name))
            return None
        if a[1] == "create":
            if folder.exists():
                sys.exit("a release with the same tag name already exists")
            (folder / "files").mkdir(parents=True)
            (folder / "about.json").write_text(json.dumps({"publishedAt": NOW, "body": Path(opt("--notes-file")).read_text()}))
            return store(files)
        if a[1] == "upload":
            return store(files)
        if a[1] == "edit":
            about = json.loads((folder / "about.json").read_text())
            (folder / "about.json").write_text(json.dumps({**about, "body": Path(opt("--notes-file")).read_text()}))
            return None
    sys.exit(f"rehearse_release.py's gh doesn't know: gh {' '.join(a)}")


def fake_curl(world, a):
    url = next(x for x in a if x.startswith("https://"))
    if url.startswith(SITE):
        f = world / "live" / url.removeprefix(SITE).split("?")[0]
        if not f.is_file():
            sys.exit("curl: (22) The requested URL returned error: 404")
        shutil.copy(f, a[a.index("-o") + 1])
    elif url.startswith(WEBHOOK):
        post = json.loads(Path(a[a.index("-d") + 1].removeprefix("@")).read_text())
        with (world / "posts").open("a") as f:
            f.write(json.dumps(post) + "\n")
    else:
        sys.exit(f"rehearse_release.py's curl doesn't know: {url}")


# ---- the workflows

def value(expr, context):
    """What a ${{ }} expression or an if: is, for the few forms these workflows use."""
    def name(m):
        word = m.group(0)
        if word[0] == "'" or word in ("true", "false"):
            return word.title() if word[0] != "'" else word
        if word == "startsWith":
            return "str.startswith"
        if word.split(".")[0] not in ("github", "steps", "needs", "secrets", "inputs"):
            raise SystemExit(f"rehearse_release.py doesn't know {word} in: {expr}")
        at = context
        for part in word.split("."):
            at = at.get(part, "") if isinstance(at, dict) else ""
        return repr(at)
    python = re.sub(r"'[^']*'|[A-Za-z_][\w.-]*", name, expr.strip()).replace("&&", " and ").replace("||", " or ")
    return eval(python, {"__builtins__": {}, "str": str})  # the expression is our own workflow's


class World:
    """GitHub's releases, the site, the Discord channel and one Build's artifacts, in a folder."""

    def __init__(self, folder, firmware, version, before):
        import yaml  # only the runner needs it, not the stand-ins
        self.dir, self.tag, self.runs, self.builds = folder, f"v{version}", 0, 0
        self.flows = {f: yaml.safe_load((ROOT / f".github/workflows/{f}.yml").read_text()) for f in ("build", "site", "discord")}
        self.pages = []  # the names of the sites this workflow run has uploaded, its earlier attempts' included
        self.stuck = False  # deploys that report success and change nothing
        self.early = ""  # added to the install page on docs-current; empty for no such branch
        self.log = ""
        bin_dir = folder / "bin"
        bin_dir.mkdir(parents=True)
        (folder / "tmp").mkdir()  # the steps' /tmp
        for tool in ("gh", "curl", "sleep"):
            (bin_dir / tool).write_text(f'#!/bin/sh\nexec "{sys.executable}" -S "{Path(__file__).resolve()}" --as {tool} "$@"\n'
                                        if tool != "sleep" else "#!/bin/sh\n")
            (bin_dir / tool).chmod(0o755)
        for v in VARIANTS:
            shutil.copytree(firmware / v, folder / "artifacts" / f"firmware-{v}" / v)
            self.pack(firmware / v, f"v{before}", before, f"firmware-{v}.zip", v)
            self.pack(firmware / v, "beta-firmware", f"{version}-beta.2", f"firmware-{v}-beta.zip", f"{v}-beta")
            self.pack(firmware / v, "beta-firmware", f"{version}-beta.1", f"firmware-{v}-beta-previous.zip", f"{v}-beta")
            shutil.unpack_archive(folder / "releases" / f"v{before}" / "files" / f"firmware-{v}.zip", folder / "live/firmware")

    def pack(self, src, tag, version, asset, name):
        """Put another version of a board's firmware on a release: the same files, each a few bytes longer."""
        out = self.dir / "pack" / name
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        manifest = json.loads((src / "manifest.json").read_text())
        manifest["version"] = version
        for b in manifest["builds"]:
            for e in [b["ota"], *b.get("parts", [])]:
                data = (src / e["path"]).read_bytes() + version.encode()
                (out / e["path"]).write_bytes(data)
                e.update(md5=hashlib.md5(data).hexdigest(), sha256=hashlib.sha256(data).hexdigest())
        (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        files = self.dir / "releases" / tag / "files"
        files.mkdir(parents=True, exist_ok=True)
        (files.parent / "about.json").write_text(json.dumps({"publishedAt": "2026-12-12T01:07:14Z", "body": "Before"}))
        shutil.make_archive(str(files / asset.removesuffix(".zip")), "zip", out.parent, name)

    def job(self, flow, job, github, **context):
        """Run a job's steps as GitHub does. Returns its result and outputs."""
        spec = self.flows[flow]["jobs"][job]
        context["github"] = {"token": "none", "repository": REPO, "sha": SHA, **github}
        if "if" in spec and not value(spec["if"], context):
            return "skipped", {}
        self.runs += 1
        work = self.dir / f"work{self.runs}"
        work.mkdir()
        steps = context["steps"] = {}
        failed = False
        for n, step in enumerate(spec["steps"]):
            what = step.get("name") or step.get("id") or step.get("uses") or "a step"
            cond = str(step.get("if", ""))
            if failed or (cond and not value(cond, context)):
                continue
            fill = lambda text: re.sub(r"\$\{\{(.*?)\}\}", lambda m: str(value(m.group(1), context)), str(text))  # noqa: E731
            if "uses" in step:
                why = self.action(step["uses"].split("@")[0], {k: fill(v) for k, v in step.get("with", {}).items()}, work)
                if why:
                    failed, self.log = True, why
                    print(f"     {flow}.yml, {job}: {what} FAILS")
                continue
            script, output = self.dir / "step.sh", self.dir / "output"
            script.write_text(fill(step["run"]).replace("/tmp/", f"{self.dir}/tmp/"))
            output.write_text("")
            env = {"PATH": f"{self.dir / 'bin'}:{os.environ['PATH']}", "HOME": str(self.dir), "LANG": "C.UTF-8",
                   "REHEARSAL": str(self.dir), "GITHUB_REPOSITORY": REPO, "GITHUB_SHA": SHA, "GITHUB_RUN_ID": "1",
                   "GITHUB_REF": github["ref"], "GITHUB_REF_NAME": github["ref"].split("/")[-1],
                   "GITHUB_EVENT_NAME": github["event_name"], "GITHUB_OUTPUT": str(output),
                   **{k: fill(v) for k, v in step.get("env", {}).items()}}
            p = subprocess.run(["bash", "-e", str(script)], cwd=work, env=env, stdin=subprocess.DEVNULL,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8")
            failed = p.returncode != 0
            print(f"     {flow}.yml, {job}: {what}" + (" FAILS" if failed else ""))
            self.log = f"{flow}.yml, {job}: {what}\n{p.stdout}"
            steps[step.get("id", n)] = {"outputs": dict(x.split("=", 1) for x in output.read_text().splitlines() if "=" in x)}
        shutil.rmtree(work)
        return "failure" if failed else "success", {k: fill(v) for k, v in spec.get("outputs", {}).items()}

    def action(self, uses, given, work):
        """What an action leaves behind. Returns why it fails, if it does."""
        store = self.dir / "artifacts"
        if uses == "actions/checkout":
            for f in subprocess.run(["git", "ls-files", "-z", "-co", "--exclude-standard"], cwd=ROOT, stdout=subprocess.PIPE,
                                    encoding="utf-8", check=True).stdout.split("\0"):
                if f and (ROOT / f).is_file():
                    (work / f).parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy(ROOT / f, work / f)
            # A version not released yet has its notes in changelog/ and under Unreleased. The release prep moves them.
            notes = work / "CHANGELOG.md"
            text = notes.read_text(encoding="utf-8")
            if not re.search(rf"^## {re.escape(self.tag)}$", text, re.M):
                lines = changelog_check.files_here(work)
                notes.write_text(promote.rename_unreleased(changelog_check.fold(text, lines), self.tag[1:]), encoding="utf-8")
                for f in lines:
                    (work / f).unlink()
            if given.get("fetch-depth") == "0":
                self.history(work)
        elif uses == "actions/upload-artifact":
            (store / given["name"]).mkdir(exist_ok=True)
            shutil.copy(work / given["path"], store / given["name"])
        elif uses == "actions/download-artifact":
            for a in store.glob(given.get("name") or given["pattern"]):
                shutil.copytree(a, work / given["path"], dirs_exist_ok=True)
        elif uses == "actions/upload-pages-artifact":
            shutil.rmtree(self.dir / "pages", ignore_errors=True)
            shutil.copytree(work / given["path"], self.dir / "pages")
            self.pages.append(given.get("name", "github-pages"))
        elif uses == "actions/deploy-pages":
            if self.pages.count(given.get("artifact_name", "github-pages")) != 1:
                return f"deploy-pages needs one artifact with its name, and this run has {self.pages}"
            if not self.stuck:
                shutil.rmtree(self.dir / "live")
                shutil.copytree(self.dir / "pages", self.dir / "live")
        else:
            raise SystemExit(f"rehearse_release.py doesn't know the action {uses}: say in action() what it leaves behind")
        return None

    def history(self, work):
        """Make the checkout a git repo on main, with an origin that has docs-current when there's an early fix."""
        who = {f"GIT_{x}_{k}": v for x in ("AUTHOR", "COMMITTER") for k, v in (("NAME", "r"), ("EMAIL", "r@invalid"))}

        def git(*a):
            subprocess.run(["git", *a], cwd=work, env={**os.environ, **who}, stdout=subprocess.DEVNULL, check=True)
        origin = self.dir / f"origin{self.runs}.git"
        git("init", "-q", "-b", "main")
        git("add", "-Af")
        git("commit", "-qm", "main")
        git("init", "-q", "--bare", str(origin))
        git("remote", "add", "origin", str(origin))
        git("push", "-q", "origin", "main")
        if self.early:
            git("checkout", "-qb", "docs-current")
            with open(work / "docs/site/index.html", "a", encoding="utf-8") as f:
                f.write(self.early)
            git("commit", "-qam", "An early page fix")
            git("push", "-q", "origin", "docs-current")
            git("checkout", "-q", "main")
            git("branch", "-qD", "docs-current")

    def build(self):
        """Build on the tag, then what discord.yml does about it."""
        self.builds += 1
        github = {"ref": f"refs/tags/{self.tag}", "event_name": "workflow_dispatch", "run_attempt": self.builds}
        result, notes = self.job("build", "notes", github)
        if result == "success":
            result, _ = self.job("build", "publish", github, needs={"notes": {"outputs": notes}})
        log = self.log
        run = {"conclusion": result, "event": "workflow_dispatch", "head_branch": self.tag, "head_sha": SHA,
               "run_started_at": f"2999-01-0{self.builds}T00:00:00Z"}
        self.job("discord", "release", {"ref": "refs/heads/dev", "event_name": "workflow_run", "event": {
            "workflow_run": run, "repository": {"default_branch": "dev"}}}, secrets={"DISCORD_RELEASES_WEBHOOK": WEBHOOK})
        if result == "failure":
            self.log = log
        return result

    def site(self):
        github = {"ref": "refs/heads/main", "event_name": "workflow_dispatch", "run_attempt": 1}
        self.pages = []
        result, gate = self.job("site", "gate", github, inputs={"from_beta": "true"})
        return self.job("site", "publish", github, needs={"gate": {"outputs": gate}})[0] if result == "success" else result

    def posts(self):
        posts = self.dir / "posts"
        return [p for p in posts.read_text().splitlines() if self.tag in p] if posts.exists() else []

    def files(self, folder):
        """Every file under one of the world's folders, by its hash."""
        at = self.dir / folder
        return {f.relative_to(at).as_posix(): hashlib.md5(f.read_bytes()).hexdigest() for f in at.rglob("*") if f.is_file()}

    def offers(self, variant):
        """The version the site offers a board, or why the board can't install it."""
        at = self.dir / "live/firmware" / variant
        if not (at / "manifest.json").is_file():
            return "nothing"
        manifest = json.loads((at / "manifest.json").read_text())
        for e in [manifest["builds"][0]["ota"], *manifest["builds"][0]["parts"]]:
            if not (at / e["path"]).is_file() or hashlib.md5((at / e["path"]).read_bytes()).hexdigest() != e["md5"]:
                return f"{manifest['version']} without its {e['path']}"
        return manifest["version"]


def made_up(folder, version):
    """Small images that pass for a Build's: each names the address its board reads updates from."""
    for v in VARIANTS:
        d = folder / v
        d.mkdir(parents=True)
        entries = []
        for kind in ("ota", "factory"):
            data = f"{kind} /firmware/{v}/manifest.json".encode()
            (d / f"g.{kind}.bin").write_bytes(data)
            entries.append({"path": f"g.{kind}.bin", "md5": hashlib.md5(data).hexdigest(), "sha256": hashlib.sha256(data).hexdigest()})
        (d / "manifest.json").write_text(json.dumps({"version": version, "builds": [{"ota": entries[0], "parts": entries[1:]}]}))
    subprocess.run(["bash", str(ROOT / "scripts/set_manifest_name.sh"), str(folder)], stdout=subprocess.DEVNULL, check=True)


def rehearse(tmp, firmware):
    version = re.search(r'^  version: "(.*)"$', (ROOT / "firmware/gameday-common.yaml").read_text(encoding="utf-8"), re.M).group(1)
    tags = re.findall(r"^## (v\d+\.\d+\.\d+)$", (ROOT / "CHANGELOG.md").read_text(encoding="utf-8"), re.M)
    before = max((t for t in tags if number(t) < number(f"v{version}")), key=number)[1:]
    small = tmp / "made-up"
    made_up(small, version)
    print(f"Rehearsing v{version}, with v{before} out before it. Nothing is published.")
    bad = 0

    def check(name, got, want):
        nonlocal bad
        print(f"{'ok  ' if got == want else 'BAD '} {name}" + ("" if got == want else f": {got}, not {want}"))
        if got != want:
            # Indented, so GitHub doesn't take a step's ::error:: for this job's own.
            print("\n".join("     | " + x for x in world.log.splitlines()[-60:]))
            bad += 1

    boards = [*VARIANTS, *(f"{v}-beta" for v in VARIANTS)]
    all_new = [version] * 2 + [f"{version}-beta.2"] * 2

    world = World(tmp / "a", firmware or small, version, before)
    old = world.files("live")
    print("-- the release")
    check("Build passes", world.build(), "success")
    check("the site offers every board its new version", [world.offers(b) for b in boards], all_new)
    check("a panel that read the manifest before still finds its files",
          [f for f in old if f.endswith("ota.bin") and old[f] not in world.files("live").values()], [])
    check("the release has its files", sorted(world.files(f"releases/v{version}/files")), sorted(
        n for v in VARIANTS for n in (f"firmware-{v}.zip", f"gameday-scoreboard-v{version}-{v}.factory.bin")))
    check("Discord has it once", len(world.posts()), 1)
    print("-- its Build again")
    check("Build passes", world.build(), "success")
    check("Discord still has it once", len(world.posts()), 1)
    print("-- the Site workflow after it")
    live = world.files("live/firmware")
    check("Site passes", world.site(), "success")
    check("the site has the same firmware", world.files("live/firmware") == live, True)
    print("-- a page fix on docs-current")
    world.early = "<!-- an early page fix -->\n"
    check("Site passes", world.site(), "success")
    check("the fix is on the site", world.early in (world.dir / "live/index.html").read_text(encoding="utf-8"), True)
    check("the site has the same firmware", world.files("live/firmware") == live, True)

    print("-- a deploy that changes nothing")
    world = World(tmp / "b", small, version, before)
    world.stuck = True
    check("Build fails", world.build(), "failure")
    check("on the live check", "The site serves this release" in world.log, True)
    check("after the release was made", (world.dir / f"releases/v{version}").is_dir(), True)
    check("Discord has nothing", len(world.posts()), 0)
    world.stuck = False
    check("run again, Build passes", world.build(), "success")
    check("Discord has it once", len(world.posts()), 1)

    print("-- GitHub can't give the beta's files")
    world = World(tmp / "c", small, version, before)
    (world.dir / "gh-down").touch()
    check("Build fails", world.build(), "failure")
    check("on the beta check", "The site has the Follow beta channel" in world.log, True)
    check("the site offers the release", [world.offers(v) for v in VARIANTS], [version] * 2)
    (world.dir / "gh-down").unlink()
    check("run again, Build passes", world.build(), "success")
    check("the site offers every board its new version", [world.offers(b) for b in boards], all_new)
    check("Discord has it once", len(world.posts()), 1)

    print("-- a board with the other board's firmware")
    world = World(tmp / "d", small, version, before)
    old = world.files("live")
    shutil.copytree(small / "moonhub75", world.dir / "artifacts/firmware-waveshare/waveshare", dirs_exist_ok=True)
    check("Build fails", world.build(), "failure")
    check("before anything goes out", (world.files("live") == old, (world.dir / f"releases/v{version}").exists(), len(world.posts())),
          (True, False, 0))
    return 1 if bad else 0


def main():
    if sys.argv[1:2] == ["--as"]:
        return {"gh": fake_gh, "curl": fake_curl}[sys.argv[2]](Path(os.environ["REHEARSAL"]), sys.argv[3:])
    with tempfile.TemporaryDirectory() as tmp:
        return rehearse(Path(tmp), Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else None)


if __name__ == "__main__":
    sys.exit(main())
