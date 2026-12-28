#!/usr/bin/env python3
"""Give each version's update files their own folder on the assembled site.

A panel keeps the file name and checksum from the last manifest it read, up
to 6 hours ago, and installs from those. So a file a manifest has named must
stay on the site, unchanged, after the next version goes out:

    firmware/waveshare/manifest.json            fixed address, names 2026.12.2/...
    firmware/waveshare/2026.12.2/manifest.json  and the files it lists
    firmware/waveshare/2026.12.1/               the version before

ESPHome's own projects publish this way (promote-r2.yml in esphome/workflows).
Their storage keeps what was uploaded before. A Pages deploy replaces the
whole site, so the version before is added back from its release zip here,
and anything older is gone with the deploy.

Releases from before this script had no folders: their manifests name
gameday-esp32s3.ota.bin beside the manifest. While the current or the
previous version went out that way, its files stay under those names too.

    python3 scripts/version_folders.py site <site dir>
        Every firmware/<variant>/ with a manifest, the beta channel included.
    python3 scripts/version_folders.py previous-beta <dir> <beta version>
        For publish-beta: put the beta about to be replaced on the
        beta-firmware prerelease beside the new zips in <dir>, as
        firmware-<variant>-beta-previous.zip.
    python3 scripts/version_folders.py --selftest
"""

import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

VERSION = re.compile(r"(\d+)\.(\d+)\.(\d+)(-beta\.\d+)?")
BETA_RELEASE = "beta-firmware"


class GitHub:
    """The releases, read with gh. Each read is retried, then fails the run."""

    def __init__(self, repo):
        self.repo = repo

    def _gh(self, *args):
        retry = Path(__file__).with_name("retry.sh").as_posix()
        out = subprocess.run([shutil.which("bash"), retry, "gh", *args], stdout=subprocess.PIPE,
                             encoding="utf-8", check=True).stdout
        # retry.sh prints its warnings ahead of the answer, which is one line.
        *warnings, answer = out.splitlines() or [""]
        for line in warnings:
            print(line)
        return answer

    def releases(self):
        return json.loads(self._gh("release", "list", "--repo", self.repo, "--limit", "200", "--exclude-drafts",
                                   "--exclude-pre-releases", "--json", "tagName", "--jq", "[.[].tagName]"))

    def assets(self, tag):
        return json.loads(self._gh("release", "view", tag, "--repo", self.repo, "--json", "assets",
                                   "--jq", "[.assets[].name]"))

    def scripts(self, tag):
        return json.loads(self._gh("api", f"repos/{self.repo}/contents/scripts?ref={tag}", "--jq", "[.[].name]"))

    def download(self, tag, asset, dest):
        self._gh("release", "download", tag, "--repo", self.repo, "-p", asset, "-O", Path(dest).as_posix(),
                 "--clobber")


def number(version):
    m = VERSION.fullmatch(version)
    if not m:
        raise ValueError(f"version '{version}' isn't YYYY.M.P or YYYY.M.P-beta.N")
    return tuple(int(x) for x in m.groups()[:3])


def release_before(hub, version):
    """Tag of the newest release older than this version's number, or None."""
    tags = [t for t in hub.releases() if re.fullmatch(r"v\d+\.\d+\.\d+", t) and number(t[1:]) < number(version)]
    return max(tags, key=lambda t: number(t[1:]), default=None)


def had_no_folders(hub, version):
    """Whether this version first reached the site without version folders.

    A release is published by its own tag's scripts. A beta is published by
    main's, which are those of the newest release before the beta's number.
    """
    tag = release_before(hub, version) if "-beta." in version else f"v{version}"
    return tag is not None and Path(__file__).name not in hub.scripts(tag)


def read_manifest(folder):
    return json.loads((folder / "manifest.json").read_text(encoding="utf-8"))


def entries(manifest):
    """The manifest's file entries: each build's OTA file and factory parts."""
    return [e for b in manifest["builds"] for e in [b.get("ota"), *b.get("parts", [])] if e]


def copy_files(src, dest):
    """Copy the files src's manifest lists, once all of them check out."""
    names = []
    for e in entries(read_manifest(src)):
        name = e["path"]
        if Path(name).name != name:
            raise ValueError(f"{src}/manifest.json names {name}, which isn't a file beside it")
        if hashlib.md5((src / name).read_bytes()).hexdigest() != e["md5"].lower():
            raise ValueError(f"{src}/{name} doesn't match its manifest's md5")
        names.append(name)
    dest.mkdir(exist_ok=True)
    for name in names:
        shutil.copyfile(src / name, dest / name)
    return names


def add_version(src, folder):
    """Add src's build to the variant's folder as <version>/; returns the version."""
    version = read_manifest(src)["version"]
    number(version)
    copy_files(src, folder / version)
    shutil.copyfile(src / "manifest.json", folder / version / "manifest.json")
    return version


def add_previous(hub, folder, version, tmp):
    """Add the version before this one; returns it, or None if there is none."""
    variant = folder.name
    if "-beta." in version:
        tag, asset = BETA_RELEASE, f"firmware-{variant}-previous.zip"
    else:
        tag, asset = release_before(hub, version), f"firmware-{variant}.zip"
    if tag is None or asset not in hub.assets(tag):
        print(f"{variant}: no {asset} on {tag}, so no version before {version} to keep")
        return None
    hub.download(tag, asset, tmp / asset)
    with zipfile.ZipFile(tmp / asset) as z:
        z.extractall(tmp)
    if read_manifest(tmp / variant)["version"] == version:
        raise ValueError(f"{asset} on {tag} is {version} itself, not the version before it")
    return add_version(tmp / variant, folder)


def version_variant(hub, folder):
    manifest = read_manifest(folder)
    version = add_version(folder, folder)
    for e in entries(manifest):
        (folder / e["path"]).unlink()
        e["path"] = f"{version}/{e['path']}"

    with tempfile.TemporaryDirectory() as tmp:
        try:
            previous = add_previous(hub, folder, version, Path(tmp))
        except Exception as err:
            # As in add_beta_channel.sh, a beta must not hold up a release.
            if "-beta." not in version:
                raise
            print(f"::warning::{folder.name}: the beta before {version} is left out: {err}")
            previous = None

    try:
        plain = next((v for v in (version, previous) if v and had_no_folders(hub, v)), None)
    except Exception as err:
        if "-beta." not in version:
            raise
        # Every beta numbered after 2026.12.1 went out with folders, so the
        # beta keeps its folders and skips only the copy under the old plain
        # names.
        print(f"::warning::{folder.name}: GitHub didn't say whether {version} went out without folders, "
              f"so its files aren't copied under their plain names: {err}")
        plain = None
    if plain:
        copy_files(folder / plain, folder)

    (folder / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"{folder.name}: {version}, before it {previous or 'none'}, without a folder {plain or 'none'}")


def version_site(hub, site):
    folders = sorted(m.parent for m in (site / "firmware").glob("*/manifest.json"))
    if not folders:
        raise SystemExit(f"::error::no firmware/<variant>/manifest.json under {site}")
    for folder in folders:
        version_variant(hub, folder)


def zip_version(path, variant):
    with zipfile.ZipFile(path) as z:
        return json.loads(z.read(f"{variant}/manifest.json"))["version"]


def previous_beta(hub, out, beta):
    stored = hub.assets(BETA_RELEASE)
    for new in sorted(out.glob("firmware-*-beta.zip")):
        variant = new.stem.removeprefix("firmware-")
        previous = out / f"{new.stem}-previous.zip"
        if new.name in stored:
            hub.download(BETA_RELEASE, new.name, previous)
            if zip_version(previous, variant) == beta:
                # A second run of the same build: the beta before it is
                # already stored under the previous name.
                previous.unlink()
                if previous.name in stored:
                    hub.download(BETA_RELEASE, previous.name, previous)
        print(f"{variant}: {beta} replaces {zip_version(previous, variant) if previous.exists() else 'nothing'}")


def selftest():
    import contextlib
    import io

    def build(folder, version):
        folder.mkdir(parents=True)
        ota, factory = f"ota {folder.name} {version}".encode(), f"factory {folder.name} {version}".encode()
        (folder / "g.ota.bin").write_bytes(ota)
        (folder / "g.factory.bin").write_bytes(factory)
        (folder / "g.elf").write_bytes(b"elf")
        (folder / "manifest.json").write_text(json.dumps({"version": version, "builds": [{
            "ota": {"path": "g.ota.bin", "md5": hashlib.md5(ota).hexdigest()},
            "parts": [{"path": "g.factory.bin", "offset": 0, "md5": hashlib.md5(factory).hexdigest()}]}]}))

    def pack(variant, version):
        buf = io.BytesIO()
        with tempfile.TemporaryDirectory() as t, zipfile.ZipFile(buf, "w") as z:
            build(Path(t, variant), version)
            for f in Path(t, variant).iterdir():
                z.write(f, f"{variant}/{f.name}")
        return buf.getvalue()

    class Fake:
        """Releases v2026.11.9 and v2026.12.0 had no folders; v2026.12.1 is the first with them."""

        def __init__(self, releases, stored=None):
            self.tags = releases
            self.files = {t: {"firmware-w.zip": pack("w", t[1:])} for t in releases}
            self.files[BETA_RELEASE] = stored or {}

        def releases(self):
            return self.tags

        def assets(self, tag):
            return list(self.files[tag])

        def scripts(self, tag):
            return ["retry.sh"] + (["version_folders.py"] if number(tag[1:]) >= (2026, 12, 1) else [])

        def download(self, tag, asset, dest):
            Path(dest).write_bytes(self.files[tag][asset])

    def deploy(hub, **variants):
        """The files of a deploy, by path under firmware/."""
        with tempfile.TemporaryDirectory() as t, contextlib.redirect_stdout(io.StringIO()) as log:
            for variant, version in variants.items():
                build(Path(t, "firmware", variant.replace("_", "-")), version)
            version_site(hub, Path(t))
            root = Path(t, "firmware")
            return {f.relative_to(root).as_posix(): f.read_bytes() for f in root.rglob("*") if f.is_file()}, log

    def installs(held, site, variant):
        """Whether a panel, or the installer, that read the manifest in `held` gets its files from `site`."""
        return all(hashlib.md5(site.get(f"{variant}/{e['path']}", b"")).hexdigest() == e["md5"]
                   for e in entries(json.loads(held[f"{variant}/manifest.json"])))

    def plain_site(variant, version):
        with tempfile.TemporaryDirectory() as t:
            build(Path(t, variant), version)
            return {f"{variant}/{f.name}": f.read_bytes() for f in Path(t, variant).iterdir()}

    old = ["v2026.12.0", "v2026.11.9", "v0.2.1"]
    last_plain = plain_site("w", "2026.12.0")
    # The bug: the next release under the same names.
    assert not installs(last_plain, plain_site("w", "2026.12.1"), "w")

    first, _ = deploy(Fake(old), w="2026.12.1")
    assert sorted(first) == ["w/2026.12.0/g.factory.bin", "w/2026.12.0/g.ota.bin", "w/2026.12.0/manifest.json",
                             "w/2026.12.1/g.factory.bin", "w/2026.12.1/g.ota.bin", "w/2026.12.1/manifest.json",
                             "w/g.elf", "w/g.factory.bin", "w/g.ota.bin", "w/manifest.json"], sorted(first)
    assert json.loads(first["w/manifest.json"])["builds"][0]["ota"]["path"] == "2026.12.1/g.ota.bin"
    assert json.loads(first["w/manifest.json"])["builds"][0]["parts"][0]["path"] == "2026.12.1/g.factory.bin"
    assert json.loads(first["w/2026.12.1/manifest.json"])["builds"][0]["ota"]["path"] == "g.ota.bin"
    assert first["w/g.ota.bin"] == b"ota w 2026.12.0"
    assert installs(last_plain, first, "w") and installs(first, first, "w")

    # A docs deploy after that release changes nothing.
    assert deploy(Fake(["v2026.12.1"] + old), w="2026.12.1")[0] == first
    # A Site run by hand from main before its tag: the plain names are still 2026.12.0's.
    early, _ = deploy(Fake(old), w="2026.12.0")
    assert early["w/g.ota.bin"] == b"ota w 2026.12.0" and "w/2026.11.9/g.ota.bin" in early
    assert installs(last_plain, early, "w") and installs(early, first, "w")

    second, _ = deploy(Fake(["v2026.12.1"] + old), w="2026.12.2")
    assert installs(first, second, "w") and installs(second, second, "w")
    assert "w/g.ota.bin" not in second and "w/2026.12.0/g.ota.bin" not in second

    # A board the release before didn't have.
    new, _ = deploy(Fake(["v2026.12.1"] + old), x="2026.12.2")
    assert sorted(new) == ["x/2026.12.2/g.factory.bin", "x/2026.12.2/g.ota.bin", "x/2026.12.2/manifest.json",
                           "x/g.elf", "x/manifest.json"], sorted(new)

    # The beta channel. 2026.12.1's betas went out from 2026.12.0's main, without folders.
    beta1 = plain_site("w-beta", "2026.12.1-beta.7")
    b1, _ = deploy(Fake(old), w_beta="2026.12.1-beta.7")
    assert installs(beta1, b1, "w-beta") and b1["w-beta/g.ota.bin"] == b"ota w-beta 2026.12.1-beta.7"
    stored = {"firmware-w-beta-previous.zip": pack("w-beta", "2026.12.1-beta.7")}
    b2, _ = deploy(Fake(["v2026.12.1"] + old, stored), w_beta="2026.12.2-beta.9")
    assert installs(beta1, b2, "w-beta") and installs(b1, b2, "w-beta") and installs(b2, b2, "w-beta")
    stored = {"firmware-w-beta-previous.zip": pack("w-beta", "2026.12.2-beta.9")}
    b3, _ = deploy(Fake(["v2026.12.1"] + old, stored), w_beta="2026.12.2-beta.12")
    assert installs(b2, b3, "w-beta") and "w-beta/g.ota.bin" not in b3

    # A bad copy of the version before: a release stops, a beta goes out without it.
    bad = Fake(["v2026.12.1"] + old, {"firmware-w-beta-previous.zip": b"not a zip"})
    b4, log = deploy(bad, w_beta="2026.12.2-beta.12")
    assert installs(b4, b4, "w-beta") and "::warning::w-beta" in log.getvalue()
    bad.files["v2026.12.1"]["firmware-w.zip"] = b"not a zip"
    try:
        deploy(bad, w="2026.12.2")
        raise SystemExit("selftest: a release went out without the one before it")
    except zipfile.BadZipFile:
        pass

    # GitHub not answering after retries stops a release, but not over its beta.
    class Down(Fake):
        """GitHub stops answering, even after retries, once `answers` reads of a tag's scripts are in."""

        def __init__(self, *args, answers):
            super().__init__(*args)
            self.answers = answers

        def scripts(self, tag):
            if self.answers == 0:
                raise subprocess.CalledProcessError(1, ["gh", "api"])
            self.answers -= 1
            return super().scripts(tag)

    stored = {"firmware-w-beta-previous.zip": pack("w-beta", "2026.12.2-beta.9")}
    try:
        deploy(Down(["v2026.12.1"] + old, stored, answers=0), w="2026.12.2", w_beta="2026.12.3-beta.2")
        raise SystemExit("selftest: a release went out without knowing how its version before went out")
    except subprocess.CalledProcessError:
        pass
    # The release's own two reads are in when GitHub goes down.
    b5, log = deploy(Down(["v2026.12.1"] + old, stored, answers=2), w="2026.12.2", w_beta="2026.12.3-beta.2")
    assert installs(b5, b5, "w") and installs(b5, b5, "w-beta") and "w-beta/2026.12.2-beta.9/g.ota.bin" in b5
    assert "::warning::w-beta" in log.getvalue() and "w-beta/g.ota.bin" not in b5

    # A file that isn't the one its manifest describes, and a version that isn't one.
    with tempfile.TemporaryDirectory() as t:
        build(Path(t, "w"), "2026.12.1")
        Path(t, "w", "g.ota.bin").write_bytes(b"cut off")
        build(Path(t, "x"), "../up")
        for folder in "w", "x":
            try:
                add_version(Path(t, folder), Path(t, folder))
                raise SystemExit(f"selftest: {folder} was accepted")
            except ValueError:
                pass

    # publish-beta: keep the beta being replaced, and on a second run the one kept before.
    cur, prev = "firmware-w-beta.zip", "firmware-w-beta-previous.zip"
    b7, b9 = pack("w-beta", "2026.12.1-beta.7"), pack("w-beta", "2026.12.2-beta.9")
    for stored, want in [({}, None), ({cur: b7}, b7), ({cur: b9}, None), ({cur: b9, prev: b7}, b7),
                         ({cur: b7, prev: pack("w-beta", "2026.12.1-beta.5")}, b7)]:
        with tempfile.TemporaryDirectory() as t, contextlib.redirect_stdout(io.StringIO()):
            Path(t, cur).write_bytes(b9)
            previous_beta(Fake(old, stored), Path(t), "2026.12.2-beta.9")
            got = Path(t, prev).read_bytes() if Path(t, prev).exists() else None
            assert got == want and Path(t, cur).read_bytes() == b9
    print("selftest ok")


def main(argv):
    if argv == ["--selftest"]:
        selftest()
    elif len(argv) == 2 and argv[0] == "site":
        version_site(GitHub(os.environ["GITHUB_REPOSITORY"]), Path(argv[1]))
    elif len(argv) == 3 and argv[0] == "previous-beta":
        previous_beta(GitHub(os.environ["GITHUB_REPOSITORY"]), Path(argv[1]), argv[2])
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
