#!/usr/bin/env python3
"""Firmware size and parser memory against firmware/budget.json.

CI measures every build and checks it against the rules below, with the
numbers in the errors, in the job summary and in budget-report.json.

Flash (the OTA image):
    - Fails when an image is over 90% of its OTA slot. The slot size comes
      from the partition table inside the build's factory image, or from a
      variant's "ota_slot" in budget.json when there is no factory image.
    - Needs the owner's approval when one pull request adds more than 32 KB
      to a variant against its base.
    - Once the image has grown more than the release block's allowance_flash
      since the last release, a pull request needs approval for the flash it
      adds itself: its growth against its base, or for the one that crosses
      the line, the part past it if that is less. One that adds none doesn't
      ask, and neither does one that changes no file the image is built from
      (--change-base): a build on another machine can measure a few bytes
      apart on the same code. With no base figure it asks for the whole
      amount past the allowance.
Static internal RAM and other heap (internal RAM on the panel): held against
the base branch's own figures, the way flash is.
    - Needs the owner's approval when one pull request adds more than 1 KB
      of static internal RAM to a build, or of heap to a read, against its
      base. So RAM a change saved stays saved with no number to lower: the
      base's next figures are the lower ones. A change to no file the image
      is built from (--change-base) isn't asked about static RAM. The
      growth is only as good as the base's figures: when the base commit
      has none yet, CI takes an older build's and says so in a notice, and
      what the base branch changed between the two counts with the pull
      request's, for or against it. The same holds for flash. With no base
      figure at all the growth can't be checked: the job still passes under
      the ceilings, and its summary says the growth was not checked.
    - Fails over the build's or read's ceiling in budget.json, approval or
      not. Raising a ceiling in a pull request needs the owner's approval.
      The base branch can go over one by itself, when two changes that each
      fit merge one after the other. A pull request that adds none to that
      figure isn't failed for it (the summary says so); the next one that
      adds is, and so are the base branch's own run and the promotion, so a
      release can't go out over a ceiling. A
      ceiling is lowered only when a release is cut (release-baseline
      --current), to the base's use plus 1 KB, so from there changes of
      under 1 KB each add up to at most that before one of them has to raise
      a ceiling. RAM saved later in the release can be spent back by changes
      of under 1 KB each, until the next release lowers the ceiling.
JSON documents (PSRAM on the panel): every read fails over budget.json's
json_ceiling, or over its own host.<read>.json where it has one (the reads
that take a whole day's or season's document). Also fails when one figure
grows more than max_growth.json against the base.

The owner approves with a commit status on a commit of the pull request:
context budget/owner-approval, state success, description exactly
"approved static_ram=<B> heap=<B> flash=<B>" (bytes, 0 where not approved).
An item passes when the largest approved figure covers it: static_ram and
heap the growth or the ceiling raise, flash the growth. The flash figure to approve is the whole
growth, the largest of any build, even when only part of it is past the
allowance. Past the allowance the check allows FLASH_JITTER over that figure,
so a yes stays good when the base branch grows under the pull request; the
32 KB and 1 KB rules have no such slack. Approval never passes the 90% limit
or a figure over its ceiling.

    python3 scripts/size_budget.py firmware <build dir> <variant> <out.json>
        Flash, static internal RAM, the OTA slot and the ELF's section sizes
        of one build: the folder build-action leaves, with its .ota.bin,
        .factory.bin and .elf.
    python3 scripts/size_budget.py host <heap.json> <out.json>
        The parser figures `make -C tests heap` printed (tests/heap_budget.cpp).
    python3 scripts/size_budget.py check <sizes dir> [--base <dir>] [--base-label <text>]
                                   [--base-budget <budget.json>] [--approvals <dir>]
                                   [--absent-ok <build,...>] [--report <out.json>]
                                   [--change-base <commit>]
        Every *.json under the sizes dir against the budget. --base gives
        the base branch's figures, for the growth columns and the JSON growth
        limit. --base-budget, the base branch's budget.json, is what makes it
        a pull request's check: it turns on every approval rule (flash and
        RAM growth against --base, a raised ceiling or allowance), so a local
        run with --base alone passes growth CI would ask about. --approvals is a
        folder of the pull request's commit statuses (one JSON file per
        commit, newest first by file name). --absent-ok names builds that may
        have no figures, like the ones a pull request into dev skips.
        --change-base is the base branch's commit in the checked-out merge;
        the files that differ from it are the pull request's own.
    python3 scripts/size_budget.py complete <sizes dir> <budget.json>
        Whether the figures are a whole base: every build and read that
        budget lists, every metric. CI skips a base branch run that stopped
        part way, so growth is never checked against half its figures.
    python3 scripts/size_budget.py release-baseline <sizes dir> <tag> [--current <sizes dir>]
        Rewrites budget.json's release block from a release's figures (the
        sizes-* artifacts of the tag's Build run). Run it when a release is cut.
        With --current (the latest dev Build run's sizes-* artifacts) it also
        lowers each static_ram and heap ceiling that sits more than 1 KB
        above what dev's figures use, to use plus 1 KB. It never raises one.
        That is the only time a ceiling is lowered: between releases the
        growth rule keeps saved RAM saved. Run it on the base branch's own
        budget.json: a second run on a file it already lowered can't raise a
        ceiling that dev has since outgrown, and the check fails a pull
        request whose ceiling is under what is used.
    python3 scripts/size_budget.py seed <sizes dir>
        Prints static_ram and heap ceilings with 10% headroom (at least 1 KB),
        for a build or read that is new.
    python3 scripts/size_budget.py --selftest

Static internal RAM is every allocated section the ELF places in the
ESP32-S3's internal data RAM (0x3FC88000 to 0x3FD00000). .dram0.dummy stands
in for the IRAM code that shares that memory, so this is the same figure as
ESPHome's "RAM:" line, and it is internal RAM the heap never gets.
"""

import contextlib
import io
import json
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

BUDGET = Path(__file__).resolve().parent.parent / "firmware" / "budget.json"
DRAM = (0x3FC88000, 0x3FD00000)
SHF_ALLOC = 0x2
SHT_NOBITS = 8
HEADROOM = 0.10
HEADROOM_MIN = 1024  # so a 20 B read is not over budget at its next 16-letter string

OTA_SLOT_LIMIT = 0.90  # an image may fill at most this share of its OTA slot
PR_FLASH_APPROVAL = 32768  # one change adding more flash than this needs approval
# One change adding more static internal RAM to a build, or heap to a read,
# than this needs approval. It is the room the ceilings leave over the base's
# use when a release is cut (HEADROOM_MIN).
PR_RAM_APPROVAL = 1024
DEFAULT_ALLOWANCE = 131072
# What an approval past the allowance covers beyond its figure. The linker
# packs the same change a little differently on each dev: 22 changes measured
# on two devs, on both boards, moved by up to 608 B (CI runs to 2026-12-30).
FLASH_JITTER = 1024

# What an image is built from: these folders, less the budget file, and
# build.yml's ESPHome version and its build job.
IMAGE_DIRS = ("firmware/", "components/")
NOT_IMAGE = ("firmware/budget.json",)
WORKFLOW = ".github/workflows/build.yml"

APPROVAL_CONTEXT = "budget/owner-approval"
APPROVAL_RE = re.compile(r"approved static_ram=(\d+) heap=(\d+) flash=(\d+)")
APPROVAL_FIGURES = ("static_ram", "heap", "flash")

# What each figure is, for the summary and the errors.
LABELS = {
    "flash": "flash (OTA image)",
    "static_ram": "static internal RAM",
    "json": "JSON documents (PSRAM on the panel)",
    "heap": "other heap (internal RAM on the panel)",
}
CAPPED = ("static_ram", "heap")  # internal RAM: a ceiling in budget.json, growth against the base

# The ELF's sections grouped the way they cost memory on the panel.
AREAS = {
    "flash code": (".flash.text",),
    "flash rodata": (".flash.rodata",),
    "internal data": (".dram0.data", ".dram0.bss"),
    "IRAM code": (".iram0.text",),
}


# ---------------------------------------------------------------- measuring

def elf_sections(elf: bytes) -> list:
    """(name, flags, addr, size) of every section in a 32-bit little-endian ELF."""
    if elf[:4] != b"\x7fELF" or elf[4] != 1 or elf[5] != 1:
        raise SystemExit("not a 32-bit little-endian ELF")
    shoff, = struct.unpack_from("<I", elf, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", elf, 0x2E)
    raw = [struct.unpack_from("<IIIIII", elf, shoff + i * shentsize) for i in range(shnum)]
    strtab = raw[shstrndx][4] if shstrndx < shnum else None
    out = []
    for name, _type, flags, addr, _off, size in raw:
        label = ""
        if strtab is not None:
            end = elf.find(b"\0", strtab + name)
            label = elf[strtab + name:end].decode("ascii", "replace")
        out.append((label, flags, addr, size))
    return out


def static_ram(elf: bytes) -> int:
    return sum(size for _n, flags, addr, size in elf_sections(elf)
               if flags & SHF_ALLOC and DRAM[0] <= addr < DRAM[1])


def section_sizes(elf: bytes) -> dict:
    """Every allocated section with a size, by name. The dummies are address
    placeholders, so only .dram0.dummy (IRAM's share of internal RAM, part of
    static_ram) is kept."""
    out = {}
    for name, flags, _addr, size in elf_sections(elf):
        if not (flags & SHF_ALLOC) or not size or not name:
            continue
        if "dummy" in name and name != ".dram0.dummy":
            continue
        out[name] = out.get(name, 0) + size
    return dict(sorted(out.items()))


def ota_slot(image: bytes) -> int:
    """The ota_0 app partition's size from the partition table in a factory
    image (0x8000 on the ESP32-S3, but any 4 KB step below the first app)."""
    offsets = [0x8000] + [o for o in range(0x1000, 0x10000, 0x1000) if o != 0x8000]
    for base in offsets:
        if image[base:base + 2] != b"\xaa\x50":
            continue
        apps = {}
        for at in range(base, min(base + 0xC00, len(image)), 32):
            magic, kind, subtype, _off, size = struct.unpack_from("<HBBII", image, at)
            if magic != 0x50AA:
                break
            if kind == 0:
                apps[subtype] = size
        if 0x10 in apps:
            return apps[0x10]
        if apps:  # a factory app with no OTA slots
            return max(apps.values())
    return 0


def measure_firmware(build: Path, variant: str) -> dict:
    ota = sorted(build.glob("*.ota.bin"))
    elf = sorted(build.glob("*.elf"))
    if len(ota) != 1 or len(elf) != 1:
        raise SystemExit(f"{build}: expected one .ota.bin and one .elf, found {len(ota)} and {len(elf)}")
    elf_bytes = elf[0].read_bytes()
    out = {"firmware": {variant: {"flash": ota[0].stat().st_size, "static_ram": static_ram(elf_bytes)}},
           "sections": {variant: section_sizes(elf_bytes)}}
    factory = sorted(build.glob("*.factory.bin"))
    slot = ota_slot(factory[0].read_bytes()) if len(factory) == 1 else 0
    if slot:
        out["ota_slot"] = {variant: slot}
    return out


def load_sizes(folder: Path) -> dict:
    """Every *.json under folder, merged by group: firmware, host, sections, ota_slot."""
    out = {}
    for f in sorted(folder.rglob("*.json")):
        for group, items in json.loads(f.read_text(encoding="utf-8")).items():
            out.setdefault(group, {}).update(items)
    return out


# ---------------------------------------------------------------- approvals

def parse_approvals(commits: list) -> dict:
    """The largest approved figure of each kind across the pull request's
    commits. commits: [{"sha", "statuses": [{"context", "state", "description",
    "creator"}, ...newest first]}]. On each commit only the newest status of
    the approval context counts, so a later failure or error status takes an
    approval back."""
    best = {k: 0 for k in APPROVAL_FIGURES}
    sources = []
    for commit in commits:
        latest = next((s for s in commit.get("statuses", []) if s.get("context") == APPROVAL_CONTEXT), None)
        if not latest or latest.get("state") != "success":
            continue
        m = APPROVAL_RE.fullmatch(latest.get("description") or "")
        if not m:
            continue
        figures = dict(zip(APPROVAL_FIGURES, (int(g) for g in m.groups())))
        for k, v in figures.items():
            best[k] = max(best[k], v)
        sources.append({"sha": commit.get("sha", ""), "creator": latest.get("creator", ""), **figures})
    return {"approved": best, "from": sources}


def load_approvals(folder: Path) -> list:
    if not folder or not folder.is_dir():
        return []
    return [json.loads(f.read_text(encoding="utf-8")) for f in sorted(folder.glob("*.json"))]


# ---------------------------------------------------------------- the change

def build_job(workflow: str) -> list:
    """build.yml's ESPHome version and the lines of its build job, which makes
    the measured images, without comments and blank lines. Empty when either
    isn't there."""
    version = re.search(r"^  ESPHOME_VERSION:.*$", workflow, re.M)
    job = re.search(r"^  build:\n((?:(?:    .*| *|  #.*)\n)+)", workflow, re.M)
    if not version or not job:
        return []
    return [version.group(0)] + [ln for ln in job.group(1).splitlines() if ln.strip() and not ln.lstrip().startswith("#")]


def changes_image(paths: list, build_before: list, build_now: list) -> bool:
    """Whether a change to these files can change a firmware image. A build
    job that wasn't found counts as changed."""
    return not build_now or build_before != build_now or any(p.startswith(IMAGE_DIRS) and p not in NOT_IMAGE for p in paths)


def image_changed(base: str, top: Path) -> bool:
    """changes_image for the checked-out commit against base. True when git
    can't say, so a change is never let off by a failed read."""
    def git(*args):
        return subprocess.run(["git", *args], cwd=top, capture_output=True, check=True).stdout.decode("utf-8", "replace")
    try:
        paths = [p for p in git("diff", "--name-only", "--no-renames", "-z", base, "HEAD").split("\0") if p]
        before, now = (build_job(git("show", f"{ref}:{WORKFLOW}")) for ref in (base, "HEAD"))
    except (OSError, subprocess.CalledProcessError) as e:
        why = getattr(e, "stderr", b"") or str(e).encode()
        print(f"::warning::Can't list what this change touches, so its growth counts: {why.decode('utf-8', 'replace').strip()}")
        return True
    return changes_image(paths, before, now)


# ---------------------------------------------------------------- checking

def fmt(n) -> str:
    return "" if n is None else f"{n:,}"


def missing(budget: dict, sizes: dict) -> list:
    """The figures budget lists that sizes doesn't have, as group.name.metric.
    A variant's ota_slot is a setting, not a figure."""
    return [f"{group}.{name}.{metric}"
            for group in ("firmware", "host")
            for name, limits in sorted(budget.get(group, {}).items())
            for metric in sorted(limits)
            if metric != "ota_slot" and metric not in sizes.get(group, {}).get(name, {})]


def figure(now, was):
    return {"now": now, "base": was, "growth": None if was is None or now is None else now - was}


def tag_version(tag):
    """v2026.11.0 -> (2026, 11, 0); None when the tag isn't a release tag."""
    m = re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)", tag or "")
    return tuple(int(x) for x in m.groups()) if m else None


def retag_errors(old_tag, new_tag, rel_flash, release_sizes) -> list:
    """A pull request that moves the release block to another tag resets the
    flash allowance, so the new baseline must be what CI measured on that tag:
    a later release tag with a Build run, and the same flash figure for every
    build. Anything else is a plain failure, not something to approve."""
    old_v, new_v = tag_version(old_tag), tag_version(new_tag)
    if new_v is None:
        return [f"release block tag {new_tag!r} is not a release tag (vYYYY.M.P)"]
    if old_v is not None and new_v <= old_v:
        return [f"release block tag {new_tag} is not newer than {old_tag}"]
    measured = (release_sizes or {}).get("firmware", {})
    if not measured:
        return [f"release block moved to {new_tag}, but CI found no Build run figures for that tag; "
                f"the tag must exist and its Build run must have finished"]
    errors = []
    for name, b in sorted(rel_flash.items()):
        want = measured.get(name, {}).get("flash")
        if want is None:
            errors.append(f"release block lists {name} at {new_tag}, but {new_tag}'s Build run has no {name} figure")
        elif b != want:
            errors.append(f"release block gives {name} {b:,} B at {new_tag}, but {new_tag}'s Build run measured {want:,} B")
    return errors


def check(budget: dict, sizes: dict, base: dict, base_label: str, absent_ok: frozenset = frozenset(),
          base_budget: dict = None, approvals: list = None, release_sizes: dict = None,
          own_image: bool = True) -> dict:
    """The whole verdict as the report: errors (plain failures), needs_approval
    (with whether an approval covers each), and every figure. base_budget and
    approvals are given on a pull request into dev only. release_sizes are the
    figures CI measured on the release block's tag, fetched only when a pull
    request changes the tag. own_image is False for a change that touches no
    file the image is built from."""
    errors, needs, notes, unchecked = [], [], [], []
    is_pr = base_budget is not None
    growth_cap = budget.get("max_growth", {})
    release = budget.get("release", {})
    rel_flash = release.get("flash", {})
    allowance = release.get("allowance_flash", DEFAULT_ALLOWANCE)
    rel_tag = release.get("tag", "the last release")
    approval = parse_approvals(approvals or [])
    report = {"base": base_label or None, "release": {"tag": release.get("tag"), "allowance_flash": allowance},
              "variants": {}, "host": {}}

    def need(kind, name, rule, amount, text, approve=None):
        """approve is the figure an approval has to cover when it isn't the
        amount itself."""
        approve = amount if approve is None else approve
        given = approval["approved"][kind]
        slack = FLASH_JITTER if given and rule == "allowance" else 0
        needs.append({"figure": kind, "name": name, "rule": rule, "needs": amount,
                      "approve": approve,
                      "approved": given + slack >= approve, "text": text})

    for group in ("firmware", "host"):
        limits = budget.get(group, {})
        measured = sizes.get(group, {})
        old_limits = (base_budget or {}).get(group, {})
        for name in sorted(set(limits) | set(measured)):
            if name not in measured:
                if name not in absent_ok:
                    errors.append(f"budget.json has {group}.{name} but nothing measured it. Remove the entry if it is gone.")
                continue
            if name not in limits:
                errors.append(f"{group}.{name} has no budget. Add it to firmware/budget.json "
                              f"(seed: python3 scripts/size_budget.py seed <sizes>).")
                continue
            entry = {}
            for metric, now in sorted(measured[name].items()):
                was = base.get(group, {}).get(name, {}).get(metric)
                what = f"{name} {LABELS.get(metric, metric)}"
                fig = figure(now, was)
                if metric in CAPPED:
                    cap = limits[name].get(metric)
                    old_cap = old_limits.get(name, {}).get(metric)
                    fig.update(cap=cap, base_cap=old_cap)
                    # The host reads are built from tests/ too, so only static
                    # RAM can be told apart by the image's files.
                    grew = fig["growth"]
                    own = own_image or metric != "static_ram"
                    if cap is None:
                        errors.append(f"{what}: no budget in firmware/budget.json")
                    elif now > cap:
                        over = f"{what} is {now:,} B, over its budget of {cap:,} B by {now - cap:,} B"
                        if not is_pr:
                            errors.append(over)
                        elif old_cap is not None and cap < old_cap:
                            # Only this change can have put the ceiling under
                            # the use, whatever it adds: a release baseline made
                            # from figures older than the base, or a slip.
                            errors.append(f"{over}; this change lowers the ceiling from {old_cap:,} B to under what is "
                                          f"used. For a release baseline, put the base branch's firmware/budget.json "
                                          f"back and run release-baseline --current with its newest figures: a second "
                                          f"run never raises a ceiling the first one lowered")
                        elif old_cap is None:
                            errors.append(f"{over}; this change adds that ceiling, so set it to at least what is used")
                        elif not own:
                            # The ceiling is no lower than the base's own and the
                            # change touches nothing the image is built from.
                            notes.append(f"{over}. This change touches no file the image is built from, so the figure "
                                         f"isn't its own and it isn't held up; a change that adds to it is, and so is "
                                         f"the release.")
                        elif grew is not None and grew <= 0:
                            # The ceiling is no lower than the base's own and the
                            # base's figure is no lower than this one, so the base
                            # went over by itself (two changes that each fit,
                            # merged one after the other). A change that adds none
                            # isn't stopped for it; the next one that adds is, and
                            # so is the promotion.
                            notes.append(f"{over}. The base branch is over it already and this change adds none, so it "
                                         f"isn't held up; the next change that adds to it is, and so is the release.")
                        elif grew is None:
                            errors.append(f"{over}; there is no base figure to tell how much this change adds")
                        else:
                            errors.append(f"{over}; this change adds {grew:,} B ({was:,} to {now:,} B). A change that "
                                          f"needs the room raises this ceiling in firmware/budget.json, with the "
                                          f"owner's approval of the raise")
                    if is_pr and cap is not None and old_cap is not None and cap > old_cap:
                        need(metric, name, "cap_raise", cap - old_cap,
                             f"{what} ceiling raised by {cap - old_cap:,} B ({old_cap:,} to {cap:,})")
                    if is_pr and own and grew is not None and grew > PR_RAM_APPROVAL:
                        need(metric, name, "pr_growth", grew,
                             f"{what} grew {grew:,} B in this change ({was:,} to {now:,} B), "
                             f"over the {PR_RAM_APPROVAL:,} B one change may add without it")
                    if is_pr and own and grew is None and metric in old_limits.get(name, {}):
                        unchecked.append(what)
                if metric == "json":
                    ceiling = limits[name].get("json", budget.get("json_ceiling"))
                    fig.update(cap=ceiling)
                    if ceiling is not None and now > ceiling:
                        errors.append(f"{what} is {now:,} B, over its ceiling of {ceiling:,} B by {now - ceiling:,} B")
                if fig["growth"] is not None and metric in growth_cap and metric != "flash" \
                        and metric not in CAPPED and fig["growth"] > growth_cap[metric]:
                    errors.append(f"{what} grew {fig['growth']:,} B ({was:,} to {now:,} B) against {base_label}; "
                                  f"one change may add at most {growth_cap[metric]:,} B")
                entry[metric] = fig
            for metric in CAPPED:
                if metric in limits[name] and metric not in measured[name]:
                    errors.append(f"{name} has a {LABELS[metric]} ceiling in firmware/budget.json, but its figures "
                                  f"have none, so nothing holds it")
            if group == "firmware":
                entry.update(flash_rules(name, entry, limits[name], sizes, base, rel_flash, rel_tag,
                                         allowance, is_pr, own_image, errors, need))
                report["variants"][name] = entry
            else:
                report["host"][name] = entry

    if base_budget is not None:
        old_rel = base_budget.get("release", {})
        old_allow = old_rel.get("allowance_flash", DEFAULT_ALLOWANCE)
        if old_rel and allowance > old_allow:
            need("flash", "release", "allowance_raise", allowance - old_allow,
                 f"release flash allowance raised by {allowance - old_allow:,} B ({old_allow:,} to {allowance:,})")
        if old_rel and old_rel.get("tag") != release.get("tag"):
            errors.extend(retag_errors(old_rel.get("tag"), release.get("tag"), rel_flash, release_sizes))
        if old_rel and old_rel.get("tag") == release.get("tag"):
            for name, b in sorted(rel_flash.items()):
                a = old_rel.get("flash", {}).get(name)
                if a is not None and b > a:
                    need("flash", name, "baseline_raise", b - a,
                         f"{name} release flash baseline raised by {b - a:,} B ({a:,} to {b:,}) with the tag still {rel_tag}")

    report["errors"] = errors
    report["notes"] = notes
    # Builds and reads the base branch's budget lists, with no base figure to
    # measure this pull request's internal RAM growth against.
    report["ram_growth_unchecked"] = unchecked
    report["needs_approval"] = needs
    report["approval"] = approval
    wanted = {k: max([n["approve"] for n in needs if n["figure"] == k], default=0) for k in APPROVAL_FIGURES}
    if any(n["rule"] == "allowance" for n in needs):
        # A build still under the allowance asks once dev takes it past.
        wanted["flash"] = max([wanted["flash"]] + [v["flash"]["growth"] or 0 for v in report["variants"].values() if "flash" in v])
    report["approval_to_cover"] = {**wanted, "description": "approved " + " ".join(f"{k}={wanted[k]}" for k in APPROVAL_FIGURES)}
    report["ok"] = not errors and all(n["approved"] for n in needs)
    return report


def flash_rules(name, entry, limits, sizes, base, rel_flash, rel_tag, allowance, is_pr, own_image, errors, need) -> dict:
    """The OTA slot limit, the release allowance and the 32 KB rule for one
    variant. Returns the report's ota_slot, release and section entries."""
    out = {}
    fl = entry.get("flash")
    now = fl["now"] if fl else None
    slot = sizes.get("ota_slot", {}).get(name) or limits.get("ota_slot")
    source = "partition table" if sizes.get("ota_slot", {}).get(name) else "budget.json" if slot else None
    if now is not None:
        if not slot:
            errors.append(f"{name}: no OTA slot size (no partition table in the factory image, "
                          f"and no ota_slot in firmware/budget.json)")
        else:
            limit = math.floor(slot * OTA_SLOT_LIMIT)
            out["ota_slot"] = {"size": slot, "source": source, "used_pct": round(100 * now / slot, 2),
                               "limit": limit, "room": limit - now, "free": slot - now}
            if now > limit:
                errors.append(f"{name} flash (OTA image) is {now:,} B, {now / slot:.1%} of its {slot:,} B OTA slot; "
                              f"the limit is {OTA_SLOT_LIMIT:.0%} ({limit:,} B)")
        was_rel = rel_flash.get(name)
        if was_rel is not None:
            used = now - was_rel
            out["release"] = {"tag": rel_tag, "flash": was_rel, "used": used, "allowance": allowance,
                              "left": allowance - used}
            past, grew = used - allowance, fl["growth"]
            if is_pr and past > 0 and own_image:
                where = f"{past:,} B past the {allowance:,} B allowance per release"
                if grew is None:
                    need("flash", name, "allowance", past,
                         f"{name} flash is {used:,} B over {rel_tag} ({was_rel:,} to {now:,} B), {where}; "
                         f"there is no base figure to tell how much this change adds")
                elif grew > past:
                    need("flash", name, "allowance", past,
                         f"{name} flash grew {grew:,} B in this change ({fl['base']:,} to {now:,} B), "
                         f"which takes the release {where}", approve=grew)
                elif grew > 0:
                    need("flash", name, "allowance", grew,
                         f"{name} flash grew {grew:,} B in this change ({fl['base']:,} to {now:,} B), "
                         f"with the release {where}")
        if is_pr and fl["growth"] is not None and fl["growth"] > PR_FLASH_APPROVAL:
            need("flash", name, "pr_growth", fl["growth"],
                 f"{name} flash grew {fl['growth']:,} B in this change ({fl['base']:,} to {now:,} B), "
                 f"over the {PR_FLASH_APPROVAL:,} B one change may add without it")
    secs = sizes.get("sections", {}).get(name, {})
    old = base.get("sections", {}).get(name) if base else None
    out["sections"] = {s: figure(v, None if old is None else old.get(s, 0)) for s, v in secs.items()}
    out["areas"] = {area: figure(sum(secs.get(s, 0) for s in parts),
                                 None if old is None else sum(old.get(s, 0) for s in parts))
                    for area, parts in AREAS.items()} if secs else {}
    out["base_sections"] = old is not None
    return out


# ---------------------------------------------------------------- summary

def summary(report: dict) -> str:
    lines = ["## Size budget", ""]
    needs = report["needs_approval"]
    waiting = [n for n in needs if not n["approved"]]
    if report["errors"]:
        lines.append("Over budget:")
        lines += [f"- {e}" for e in report["errors"]]
        lines.append("")
    if waiting:
        lines.append("Needs the owner's approval:")
        lines += [f"- {n['text']}" for n in waiting]
        a = report["approval_to_cover"]
        lines += ["", f"A commit status on this pull request covers them: context `{APPROVAL_CONTEXT}`, "
                      f"state success, description `{a['description']}`.", ""]
        if report["errors"]:
            lines += ["It doesn't pass what is over budget above. Fix that first: a raised ceiling changes the "
                      "figure to approve.", ""]
    approved = [n for n in needs if n["approved"]]
    if approved:
        lines.append("Approved by the owner:")
        lines += [f"- {n['text']}" for n in approved]
        lines.append("")
    skipped = report.get("ram_growth_unchecked") or []
    if not report["errors"] and not waiting and not skipped:
        lines += ["This change is within the budget." if report.get("notes") else "Everything is within the budget.", ""]
    if skipped:
        # Said whatever else the job found: an approval asked for in the same
        # run would otherwise read as covering RAM nobody measured.
        some = ", ".join(skipped[:3]) + (f" and {len(skipped) - 3} more" if len(skipped) > 3 else "")
        lines += [f"Internal RAM growth was NOT checked: no figure from the base branch for {some}. "
                  f"Run this job again once the base branch has built.", ""]
    if report.get("notes"):
        lines.append("Over a ceiling, not from this change:")
        lines += [f"- {n}" for n in report["notes"]]
        lines.append("")
    lines.append(f"Base: {report['base']}" if report["base"] else "No base figures (not a pull request, or none found).")
    rel = report["release"]
    lines += [f"Release baseline: {rel['tag'] or 'none'}, allowance {fmt(rel['allowance_flash'])} B of flash per release.", ""]

    lines += ["### Flash", "", "| Build | Base | Now | Change | OTA slot | Used | Room to 90% | Since release | Allowance left |",
              "|---|--:|--:|--:|--:|--:|--:|--:|--:|"]
    for name, v in report["variants"].items():
        f, slot, r = v.get("flash") or {}, v.get("ota_slot") or {}, v.get("release") or {}
        change = "" if f.get("growth") is None else f"{f['growth']:+,}"
        since = "" if not r else f"{r['used']:+,}"
        used = "" if not slot else f"{slot['used_pct']}%"
        lines.append(f"| {name} | {fmt(f.get('base'))} | {fmt(f.get('now'))} | {change} | {fmt(slot.get('size'))} | "
                     f"{used} | {fmt(slot.get('room'))} | {since} | {fmt(r.get('left'))} |")

    change = lambda f: "" if f.get("growth") is None else f"{f['growth']:+,}"
    left = lambda f: "" if f.get("cap") is None else f"{f['cap'] - f['now']:,}"
    lines += ["", "### Static internal RAM", "", "| Build | Base | Now | Change | Ceiling | Left |", "|---|--:|--:|--:|--:|--:|"]
    for name, v in report["variants"].items():
        f = v.get("static_ram")
        if f:
            lines.append(f"| {name} | {fmt(f['base'])} | {fmt(f['now'])} | {change(f)} | {fmt(f.get('cap'))} | {left(f)} |")
    lines += ["", "### ESPN reads on the host", "",
              "| Read | Heap | Change | Ceiling | Left | JSON | Change | Ceiling |", "|---|--:|--:|--:|--:|--:|--:|--:|"]
    for name, v in report["host"].items():
        h, j = v.get("heap") or {}, v.get("json") or {}
        lines.append(f"| {name} | {fmt(h.get('now'))} | {change(h)} | {fmt(h.get('cap'))} | {left(h)} | "
                     f"{fmt(j.get('now'))} | {change(j)} | {fmt(j.get('cap'))} |")

    lines += ["", "### ELF sections", ""]
    for name, v in report["variants"].items():
        if not v.get("sections"):
            continue
        lines.append(f"**{name}**" + ("" if v["base_sections"] else ": no base section figures yet"))
        lines += ["", "| Section | Base | Now | Change |", "|---|--:|--:|--:|"]
        for label, f in list(v["areas"].items()) + list(v["sections"].items()):
            change = "" if f["growth"] is None else f"{f['growth']:+,}"
            lines.append(f"| {label} | {fmt(f['base'])} | {fmt(f['now'])} | {change} |")
        lines.append("")
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------- budget file

def with_headroom(v: int) -> int:
    return max(math.ceil(v * (1 + HEADROOM)), v + HEADROOM_MIN)


def seed(sizes: dict) -> dict:
    out = {}
    for group in ("firmware", "host"):
        out[group] = {name: {m: with_headroom(v) for m, v in sorted(figs.items()) if m in CAPPED}
                      for name, figs in sorted(sizes.get(group, {}).items())}
    return out


def ratchet(budget: dict, sizes: dict) -> list:
    """Lowers each ceiling to its figure's use plus HEADROOM_MIN when that is
    under it, so a release starts with at most that much room. sizes are dev's
    newest figures; a ceiling with no figure stays. Never raises one. Returns
    "group.name.metric old -> new" lines."""
    lowered = []
    for group in ("firmware", "host"):
        for name, caps in sorted(budget.get(group, {}).items()):
            for m in CAPPED:
                used = sizes.get(group, {}).get(name, {}).get(m)
                if m not in caps or used is None:
                    continue
                want = used + HEADROOM_MIN
                if want < caps[m]:
                    lowered.append(f"{group}.{name}.{m} {caps[m]:,} -> {want:,}")
                    caps[m] = want
    return lowered


def release_baseline(budget: dict, sizes: dict, tag: str, current: dict = None) -> dict:
    flash = {name: figs["flash"] for name, figs in sorted(sizes.get("firmware", {}).items()) if "flash" in figs}
    if not flash:
        raise SystemExit("no firmware flash figures in that folder")
    old = budget.get("release", {})
    budget["release"] = {"tag": tag, "flash": flash,
                         "allowance_flash": old.get("allowance_flash", DEFAULT_ALLOWANCE)}
    if current is None:
        print("no --current figures, so no RAM ceiling was lowered")
        return budget
    gaps = [g for g in missing(budget, current) if g.split(".")[-1] in CAPPED]
    if gaps:
        raise SystemExit("--current has no figure for " + ", ".join(gaps) + ", so those ceilings would stay where they "
                         "are. Download every sizes-* artifact of dev's newest complete Build run. Nothing written.")
    lowered = ratchet(budget, current)
    for line in lowered:
        print(f"lowered {line}")
    over = [(f"{group}.{name}.{m}", current[group][name][m] - caps[m], caps[m])
            for group in ("firmware", "host") for name, caps in sorted(budget.get(group, {}).items())
            for m in CAPPED if m in caps and current[group][name][m] > caps[m]]
    for what, by, cap in over:
        print(f"dev is over {what} by {by:,} B (ceiling {cap:,}): the promotion fails until a change raises that "
              f"ceiling with the owner's approval or gives the RAM back. If an earlier run here lowered it, start "
              f"again from dev's firmware/budget.json: this never raises a ceiling")
    if not lowered and not over:
        print("every RAM ceiling is within 1 KB of dev's use; none lowered")
    return budget


# ---------------------------------------------------------------- commands

def arg(args: list, flag: str, default=None):
    return args[args.index(flag) + 1] if flag in args else default


def run_check(args: list) -> int:
    sizes_dir = Path(args[0])
    base_dir = Path(arg(args, "--base")) if "--base" in args else None
    base_label = arg(args, "--base-label", "")
    absent_ok = frozenset(filter(None, arg(args, "--absent-ok", "").split(",")))
    base_budget_file = Path(arg(args, "--base-budget")) if "--base-budget" in args else None
    approvals_dir = Path(arg(args, "--approvals")) if "--approvals" in args else None
    report_file = arg(args, "--report")
    budget = json.loads(BUDGET.read_text(encoding="utf-8"))
    base = load_sizes(base_dir) if base_dir and base_dir.is_dir() else {}
    if not base:
        base_label = ""
    base_budget = None
    if base_budget_file and base_budget_file.is_file():
        base_budget = json.loads(base_budget_file.read_text(encoding="utf-8"))
    sizes = load_sizes(sizes_dir)
    release_dir = Path(arg(args, "--release-sizes")) if "--release-sizes" in args else None
    release_sizes = load_sizes(release_dir) if release_dir and release_dir.is_dir() and any(release_dir.iterdir()) else None
    report = check(budget, sizes, base, base_label or "the base branch", absent_ok,
                   base_budget, load_approvals(approvals_dir), release_sizes,
                   image_changed(arg(args, "--change-base"), BUDGET.parent.parent) if "--change-base" in args else True)
    report["base"] = base_label or None
    text = summary(report)
    if report_file:
        Path(report_file).write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    # A build or read new in this change has no base figure, so its growth
    # isn't checked. Say so rather than pass it quietly.
    unchecked = [m for m in missing(sizes, base) if m.split(".")[-1] in ("static_ram", "heap", "json", "flash")] if base else []
    out = os.environ.get("GITHUB_STEP_SUMMARY")
    if out:
        with open(out, "a", encoding="utf-8") as f:
            f.write(text)
    print(text)
    for u in unchecked:
        print(f"::warning file=firmware/budget.json::{u} has no figure in {base_label or 'the base'}, so its growth isn't checked")
    for n in report["notes"]:
        print(f"::warning file=firmware/budget.json::{n}")
    for e in report["errors"]:
        print(f"::error file=firmware/budget.json::{e}")
    for n in report["needs_approval"]:
        if not n["approved"]:
            print(f"::error::Needs the owner's approval: {n['text']}")
    return 0 if report["ok"] else 1


def run_complete(args: list) -> int:
    budget = json.loads(Path(args[1]).read_text(encoding="utf-8"))
    gaps = missing(budget, load_sizes(Path(args[0])))
    for g in gaps:
        print(f"no figure for {g}")
    return 1 if gaps else 0


def run_release_baseline(args: list) -> int:
    budget = json.loads(BUDGET.read_text(encoding="utf-8"))
    current = load_sizes(Path(arg(args, "--current"))) if "--current" in args else None
    budget = release_baseline(budget, load_sizes(Path(args[0])), args[1], current)
    # newline="\n": on Windows write_text would write CRLF and the PR would rewrite every line.
    BUDGET.write_text(json.dumps(budget, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps(budget["release"], indent=2))
    return 0


# ---------------------------------------------------------------- selftest

def fake_elf(secs: list) -> bytes:
    """secs: (name, flags, addr, size). Adds the null section and .shstrtab."""
    names = b"\0" + b"".join(n.encode() + b"\0" for n, *_ in secs) + b".shstrtab\0"
    head = bytearray(52)
    head[:6] = b"\x7fELF\x01\x01"
    count = len(secs) + 2
    struct.pack_into("<I", head, 0x20, 52)
    struct.pack_into("<HHH", head, 0x2E, 40, count, count - 1)
    strtab_off = 52 + 40 * count
    body, at = [struct.pack("<10I", *([0] * 10))], 1
    for n, f, a, s in secs:
        body.append(struct.pack("<10I", at, 1, f, a, 0, s, 0, 0, 4, 0))
        at += len(n) + 1
    body.append(struct.pack("<10I", at, 3, 0, 0, strtab_off, len(names), 0, 0, 1, 0))
    return bytes(head) + b"".join(body) + names


def fake_factory(apps: list) -> bytes:
    """A factory image with a partition table at 0x8000: apps are (subtype, size)."""
    image = bytearray(0x9000)
    at = 0x8000
    for kind, subtype, size in [(1, 0, 0x2000)] + [(0, st, sz) for st, sz in apps]:
        struct.pack_into("<HBBII", image, at, 0x50AA, kind, subtype, 0x10000, size)
        at += 32
    image[at:at + 2] = b"\xeb\xeb"
    return bytes(image)


def selftest() -> None:
    # Sections: one DRAM section counted, one flash and one non-allocated
    # section left out of static RAM; the dummies out of the section list.
    elf = fake_elf([(".dram0.bss", SHF_ALLOC, 0x3FC9BD00, 300), (".flash.text", SHF_ALLOC, 0x42000020, 5000),
                    (".debug_info", 0, 0x3FC90000, 7), (".flash_rodata_dummy", SHF_ALLOC, 0x3C000020, 9000),
                    (".dram0.dummy", SHF_ALLOC, 0x3FC88000, 40)])
    assert static_ram(elf) == 340
    assert section_sizes(elf) == {".dram0.bss": 300, ".dram0.dummy": 40, ".flash.text": 5000}

    # OTA slot from the partition table: ota_0, else the factory app.
    assert ota_slot(fake_factory([(0x10, 7936 * 1024), (0x11, 7936 * 1024)])) == 7936 * 1024
    assert ota_slot(fake_factory([(0x00, 4096 * 1024)])) == 4096 * 1024
    assert ota_slot(bytes(0x9000)) == 0

    # Approvals: the newest status of the context per commit, exact wording,
    # the largest figure across commits.
    st = lambda d, state="success", ctx=APPROVAL_CONTEXT: {"context": ctx, "state": state, "description": d, "creator": "o"}
    a = parse_approvals([
        {"sha": "c3", "statuses": [st("approved static_ram=600 heap=0 flash=0")]},
        {"sha": "c2", "statuses": [st("approved static_ram=0 heap=0 flash=40000", "failure"),
                                   st("approved static_ram=0 heap=0 flash=40000")]},
        {"sha": "c1", "statuses": [st("approved static_ram=9 heap=9 flash=9", ctx="other"),
                                   st("approved static_ram=100 heap=50 flash=1000")]},
        {"sha": "c0", "statuses": [st("approved static_ram=900 heap=0 flash=0 please")]},
    ])
    assert a["approved"] == {"static_ram": 600, "heap": 50, "flash": 1000}, a
    assert [s["sha"] for s in a["from"]] == ["c3", "c1"]

    slot = 1000_000
    sizes = lambda flash, ram=50, heap=10, js=100: {
        "firmware": {"a": {"flash": flash, "static_ram": ram}}, "host": {"x": {"heap": heap, "json": js}},
        "ota_slot": {"a": slot}, "sections": {"a": {".flash.text": flash - 100, ".dram0.bss": ram}}}
    budget = {"max_growth": {"json": 50},
              "release": {"tag": "v1", "flash": {"a": 800_000}, "allowance_flash": 100_000},
              "firmware": {"a": {"static_ram": 60}}, "host": {"x": {"heap": 20}}}
    pr = lambda bud=budget, now=None, was=None, base_bud=None, appr=None: check(
        bud, now or sizes(850_000), was if was is not None else sizes(840_000), "dev", frozenset(),
        base_bud if base_bud is not None else budget, appr)

    ok = pr()
    assert ok["ok"] and ok["errors"] == [] and ok["needs_approval"] == [], ok
    v = ok["variants"]["a"]
    assert v["ota_slot"] == {"size": slot, "source": "partition table", "used_pct": 85.0, "limit": 900_000, "room": 50_000,
                              "free": 150_000}
    assert v["release"] == {"tag": "v1", "flash": 800_000, "used": 50_000, "allowance": 100_000, "left": 50_000}
    assert v["areas"]["flash code"] == {"now": 849_900, "base": 839_900, "growth": 10_000}
    assert v["base_sections"] and ok["host"]["x"]["json"]["growth"] == 0

    # 90% of the slot: a plain failure that no approval passes.
    full = pr(now=sizes(900_001), was=sizes(899_000), appr=[{"sha": "c", "statuses": [st("approved static_ram=0 heap=0 flash=999999")]}])
    assert not full["ok"] and len(full["errors"]) == 1 and "90%" in full["errors"][0], full["errors"]

    # The release allowance: under it nothing is asked. big_bud's line is at
    # 850,000 B (800,000 at the release plus 50,000).
    within = pr(now=sizes(895_000), was=sizes(890_000))
    assert within["ok"] and within["variants"]["a"]["release"]["left"] == 5_000
    big_bud = {**budget, "release": {**budget["release"], "allowance_flash": 50_000}}
    yes = lambda flash: [{"sha": "c", "statuses": [st(f"approved static_ram=0 heap=0 flash={flash}")]}]

    def past(now, was, appr=None, own=True):
        r = check(big_bud, sizes(now), sizes(was) if was else {}, "dev", frozenset(), big_bud, appr, None, own)
        return r["ok"], [(n["rule"], n["needs"], n["approve"]) for n in r["needs_approval"]], r

    assert past(850_000, 849_000)[:2] == (True, [])
    # Crossing it: 280 B of growth, 16 B of it past the line. The figure to
    # record is the whole growth.
    ok, asked, r = past(850_016, 849_736)
    assert (ok, asked) == (False, [("allowance", 16, 280)]), asked
    assert r["approval_to_cover"]["description"] == "approved static_ram=0 heap=0 flash=280"
    assert "grew 280 B in this change" in r["needs_approval"][0]["text"] and "16 B past the 50,000 B" in r["needs_approval"][0]["text"]
    # Past it with growth: the change's own bytes, however far past dev is.
    ok, asked, r = past(860_000, 859_720)
    assert (ok, asked) == (False, [("allowance", 280, 280)]), asked
    assert "grew 280 B in this change (859,720 to 860,000 B), with the release 10,000 B past" in r["needs_approval"][0]["text"]
    # Past it with none, or less than none.
    assert past(860_000, 860_000)[:2] == (True, []) and past(859_000, 860_000)[:2] == (True, [])
    # No base figure: the whole amount past the line, as nothing tells whose it is.
    ok, asked, r = past(860_000, None)
    assert (ok, asked) == (False, [("allowance", 10_000, 10_000)]) and "no base figure" in r["needs_approval"][0]["text"]
    assert past(860_000, None, yes(10_000))[0]
    # A change to no file the image is built from doesn't ask for the 96 B
    # another machine's build measures over CI's.
    assert past(860_096, 860_000, own=False)[:2] == (True, []) and not past(860_096, 860_000)[0]
    # A yes to the change that crossed the line stays good after dev grows by
    # 9,000 B, and after the same code lands a few bytes bigger there.
    assert past(850_016, 849_736, yes(280))[0]
    assert past(859_016, 858_736, yes(280))[0]
    assert past(859_016 + FLASH_JITTER, 858_736, yes(280))[0]
    assert not past(859_016 + FLASH_JITTER + 1, 858_736, yes(280))[0]
    # A yes to 5,000 B doesn't cover 9,000 B because only 4,016 B are past.
    assert past(850_016, 845_016, yes(5_000))[0] and not past(854_016, 845_016, yes(5_000))[0]
    # The 32 KB rule takes the exact figure.
    ok, _, r = past(900_000, 859_936, yes(40_000))
    assert not ok and [(n["rule"], n["approved"]) for n in r["needs_approval"]] == [("allowance", True), ("pr_growth", False)]
    # The figure to record covers a build that isn't past the line yet.
    two = lambda a, b: {"firmware": {"a": {"flash": a}, "b": {"flash": b}}, "ota_slot": {"a": slot, "b": slot}}
    two_bud = {"release": {"tag": "v1", "flash": {"a": 800_000, "b": 800_000}, "allowance_flash": 50_000}, "firmware": {"a": {}, "b": {}}}
    r = check(two_bud, two(860_300, 842_000), two(860_000, 840_000), "dev", frozenset(), two_bud)
    assert [(n["name"], n["needs"]) for n in r["needs_approval"]] == [("a", 300)] and r["approval_to_cover"]["flash"] == 2_000
    # The slack belongs to a flash yes; without one every byte asks.
    assert not past(850_016, 849_736, yes(0))[0] and not past(860_016, 860_000)[0]

    # What can change an image.
    pins = ["ESPHOME_VERSION: \"2026.12.3\""]
    assert not changes_image(["scripts/pr_check.py", ".github/workflows/build.yml", "firmware/budget.json", "docs/firmware/x.md"], pins, pins)
    assert changes_image(["components/gameday/golf.h"], pins, pins) and changes_image(["firmware/gameday.yaml"], pins, pins)
    assert changes_image([WORKFLOW], pins, ["ESPHOME_VERSION: \"2027.1.0\""])
    build_yml = (BUDGET.parent.parent / WORKFLOW).read_text(encoding="utf-8")
    job = build_job(build_yml)
    assert job[0].startswith("  ESPHOME_VERSION:") and any("uses: esphome/build-action@" in ln for ln in job)
    assert any("Measure flash and static RAM" in ln for ln in job) and not any("Check the budget" in ln for ln in job)
    assert build_job("env:\n  ESPHOME_VERSION: 1\njobs:\n  other:\n    x: 1\n") == [] and changes_image([], [], [])

    # One change adding more than 32 KB.
    jump = pr(now=sizes(850_000), was=sizes(800_000))
    assert [(n["rule"], n["needs"]) for n in jump["needs_approval"]] == [("pr_growth", 50_000)], jump["needs_approval"]
    assert not pr(now=sizes(850_000), was=sizes(800_000),
                  appr=[{"sha": "c", "statuses": [st("approved static_ram=0 heap=0 flash=49999")]}])["ok"]
    assert pr(now=sizes(850_000), was=sizes(800_000),
              appr=[{"sha": "c", "statuses": [st("approved static_ram=0 heap=0 flash=50000")]}])["ok"]
    # No growth rules off a pull request into dev.
    assert check(budget, sizes(850_000), sizes(800_000), "dev")["ok"]

    # Static RAM and heap ceilings: over one fails; a raise needs approval.
    capped = pr(now=sizes(850_000, ram=61))
    assert len(capped["errors"]) == 1 and "over its budget of 60 B" in capped["errors"][0]
    raised_bud = {**budget, "firmware": {"a": {"static_ram": 660}}, "host": {"x": {"heap": 25}}}
    raised = pr(bud=raised_bud, now=sizes(850_000, ram=61))
    assert [(n["figure"], n["needs"]) for n in raised["needs_approval"]] == [("static_ram", 600), ("heap", 5)]
    assert raised["needs_approval"][0]["text"] == "a static internal RAM ceiling raised by 600 B (60 to 660)"
    assert not raised["ok"] and raised["errors"] == []
    assert not pr(bud=raised_bud, appr=[{"sha": "c", "statuses": [st("approved static_ram=600 heap=0 flash=0")]}])["ok"]
    assert pr(bud=raised_bud, appr=[{"sha": "c", "statuses": [st("approved static_ram=600 heap=5 flash=0")]}])["ok"]
    # Over the ceiling is a plain failure, approval or not.
    assert "over its budget of 660 B" in pr(bud=raised_bud, now=sizes(850_000, ram=661), appr=[
        {"sha": "c", "statuses": [st("approved static_ram=9999 heap=5 flash=0")]}])["errors"][0]

    # Internal RAM against the base's own figures. The ceilings (200,000 B a
    # build, 50,000 B a read) are far off and the same on both sides, so
    # budget.json has nothing to do with any of these.
    ram_bud = {**budget, "firmware": {"a": {"static_ram": 200_000}}, "host": {"x": {"heap": 50_000}}}
    ram_yes = lambda ram=0, heap=0: [{"sha": "c", "statuses": [st(f"approved static_ram={ram} heap={heap} flash=0")]}]

    def ram(now, was, appr=None, own=True, heap=(10, 10), is_pr=True):
        r = check(ram_bud, sizes(850_000, ram=now, heap=heap[0]), sizes(850_000, ram=was, heap=heap[1]) if was else {},
                  "dev", frozenset(), ram_bud if is_pr else None, appr, None, own)
        return r["ok"], [(n["figure"], n["rule"], n["needs"]) for n in r["needs_approval"]], r

    # A change that adds none passes wherever dev's figure is, 88 B or 38 KB
    # under the ceiling, and so does one that adds 1 KB or gives some back.
    for dev in (199_912, 161_000, 120_000):
        assert ram(dev, dev)[:2] == (True, []), dev
    assert ram(121_024, 120_000)[:2] == (True, []) and ram(119_000, 120_000)[:2] == (True, [])
    # One byte more than 1 KB asks, with the growth as the figure to approve.
    ok, asked, r = ram(121_025, 120_000)
    assert (ok, asked) == (False, [("static_ram", "pr_growth", 1_025)]) and r["errors"] == [], asked
    assert r["needs_approval"][0]["text"] == ("a static internal RAM grew 1,025 B in this change (120,000 to 121,025 B), "
                                              "over the 1,024 B one change may add without it")
    assert r["approval_to_cover"]["description"] == "approved static_ram=1025 heap=0 flash=0"
    assert "Needs the owner's approval:" in summary(r)
    assert not ram(121_025, 120_000, ram_yes(1_024))[0] and ram(121_025, 120_000, ram_yes(1_025))[0]
    # A saving stays with no follow-up: after 18,000 B came off dev, the next
    # change is measured from the lower figure, under the same ceiling.
    assert ram(102_000, 120_000)[:2] == (True, [])
    assert ram(103_025, 102_000)[:2] == (False, [("static_ram", "pr_growth", 1_025)])
    assert ram(120_000, 102_000)[1] == [("static_ram", "pr_growth", 18_000)]
    # The same for a read's heap, with its own figure.
    ok, asked, r = ram(120_000, 120_000, heap=(3_025, 2_000))
    assert (ok, asked) == (False, [("heap", "pr_growth", 1_025)]), asked
    assert r["approval_to_cover"]["description"] == "approved static_ram=0 heap=1025 flash=0"
    assert not ram(120_000, 120_000, ram_yes(ram=1_025), heap=(3_025, 2_000))[0]
    assert ram(120_000, 120_000, ram_yes(heap=1_025), heap=(3_025, 2_000))[0]
    assert ram(120_000, 120_000, heap=(3_024, 2_000))[:2] == (True, [])
    # A change to no file the image is built from isn't asked about static
    # RAM that dev gained under it; the reads are built from tests/ too.
    assert ram(121_025, 120_000, own=False)[:2] == (True, [])
    assert not ram(120_000, 120_000, own=False, heap=(3_025, 2_000))[0]
    # No base figure, or not a pull request into dev: only the ceiling.
    assert ram(150_000, None)[:2] == (True, []) and ram(150_000, 120_000, is_pr=False)[:2] == (True, [])
    # The base over a ceiling by itself (two changes that each fit, merged one
    # after the other): a change that adds none, or gives some back, passes
    # and the summary says why; one byte more fails, and no approval passes it.
    ok, asked, r = ram(200_176, 200_176)
    assert (ok, asked, r["errors"]) == (True, [], []), r["errors"]
    assert len(r["notes"]) == 1 and "over its budget of 200,000 B by 176 B" in r["notes"][0]
    assert "Over a ceiling, not from this change:" in summary(r) and "The base branch is over it already" in r["notes"][0]
    assert "This change is within the budget." in summary(r) and "Everything is within" not in summary(r)
    assert ram(200_076, 200_176)[0] and ram(200_176, 200_176, heap=(50_090, 50_100))[0]
    ok, _, r = ram(200_177, 200_176, ram_yes(9_999))
    assert not ok and r["notes"] == [] and "over its budget of 200,000 B by 177 B; this change adds 1 B" in r["errors"][0]
    assert not ram(120_000, 120_000, heap=(50_101, 50_100))[0]
    # A change to no file the image is built from didn't add the static RAM;
    # a read's heap can still be its own.
    assert ram(200_177, 200_176, own=False)[0] and not ram(120_000, 120_000, own=False, heap=(50_101, 50_100))[0]
    # A change that lowers a ceiling to under what is used put it there
    # itself, whatever it adds: it fails, and isn't told the base was over.
    # Lowering one to the use or above, as a release does, passes.
    low = {**ram_bud, "firmware": {"a": {"static_ram": 119_000}}, "host": {"x": {"heap": 9}}}
    for own in (True, False):
        r = check(low, sizes(850_000, ram=120_000, heap=10), sizes(850_000, ram=120_000, heap=10), "dev", frozenset(),
                  ram_bud, ram_yes(9_999, 9_999), None, own)
        assert not r["ok"] and r["notes"] == [] and r["needs_approval"] == [], (own, r["notes"])
        assert ["lowers the ceiling from 200,000 B to under" in e or "lowers the ceiling from 50,000 B to under" in e
                for e in r["errors"]] == [True, True], r["errors"]
    assert "run release-baseline --current with its newest figures" in r["errors"][0]
    # A ceiling that is new in the change and under the use fails too.
    fresh = {**ram_bud, "firmware": {"a": {}}}
    r = check(low, sizes(850_000, ram=120_000), sizes(850_000, ram=120_000), "dev", frozenset(), fresh, None, None, False)
    assert [e for e in r["errors"] if "this change adds that ceiling" in e and e.startswith("a static")] and r["notes"] == []
    # A change to budget.json alone (no image file) is still asked about the
    # ceiling it raises, and a raise that stops short of the use fails.
    taller = {**ram_bud, "firmware": {"a": {"static_ram": 201_000}}}
    r = check(taller, sizes(850_000, ram=120_000), sizes(850_000, ram=120_000), "dev", frozenset(), ram_bud, None, None, False)
    assert not r["ok"] and [(n["rule"], n["needs"]) for n in r["needs_approval"]] == [("cap_raise", 1_000)]
    r = check(taller, sizes(850_000, ram=201_500), sizes(850_000, ram=199_000), "dev", frozenset(), ram_bud, ram_yes(2_500))
    assert not r["ok"] and "over its budget of 201,000 B by 500 B; this change adds 2,500 B" in r["errors"][0]
    assert [(n["rule"], n["approved"]) for n in r["needs_approval"]] == [("cap_raise", True), ("pr_growth", True)]
    assert "It doesn't pass what is over budget above" in summary(check(
        taller, sizes(850_000, ram=201_500), sizes(850_000, ram=199_000), "dev", frozenset(), ram_bud))
    # With no image file changed the note says that, not that the base was
    # over: here the base is under and another machine's build measures 2 B more.
    r = ram(200_001, 199_999, own=False)[2]
    assert r["ok"] and "touches no file the image is built from" in r["notes"][0] and "already" not in r["notes"][0]
    # No base figure: static RAM isn't reported unchecked for a change to no
    # image file, a read's heap is, and a read that is new in the change isn't.
    assert ram(150_000, None, own=False)[2]["ram_growth_unchecked"] == ["x other heap (internal RAM on the panel)"]
    newer = {**ram_bud, "host": {}}
    assert check(ram_bud, sizes(850_000, ram=150_000), {}, "dev", frozenset(), newer)["ram_growth_unchecked"] == ["a static internal RAM"]
    # Said even when the same run asks for an approval, so a yes to the flash
    # isn't read as covering RAM nobody measured.
    r = check({**ram_bud, "release": {**budget["release"], "allowance_flash": 10_000}}, sizes(850_000, ram=150_000), {},
              "dev", frozenset(), ram_bud)
    assert not r["ok"] and r["needs_approval"] and "growth was NOT checked" in summary(r)
    # A ceiling with no figure behind it is an error, not a quiet pass.
    bare = sizes(850_000)
    del bare["firmware"]["a"]["static_ram"]
    assert "a has a static internal RAM ceiling" in check(ram_bud, bare, {}, "dev")["errors"][0]
    fits = {**ram_bud, "firmware": {"a": {"static_ram": 120_000}}, "host": {"x": {"heap": 10}}}
    assert check(fits, sizes(850_000, ram=120_000, heap=10), sizes(850_000, ram=120_000, heap=10), "dev", frozenset(), ram_bud)["ok"]
    # With no base figure, or off a pull request into dev, over is over.
    assert "no base figure" in ram(200_001, None)[2]["errors"][0]
    assert "over its budget of 200,000 B by 1 B" in ram(200_001, 200_001, is_pr=False)[2]["errors"][0]
    # No base figure: the growth can't be checked, and the summary says so
    # in place of "Everything is within the budget".
    r = ram(150_000, None)[2]
    assert r["ram_growth_unchecked"] == ["a static internal RAM", "x other heap (internal RAM on the panel)"]
    assert "growth was NOT checked" in summary(r) and "Everything is within" not in summary(r)
    assert ram(150_000, 150_000)[2]["ram_growth_unchecked"] == [] and "Everything is within the budget." in summary(ram(150_000, 150_000)[2])
    assert ram(150_000, None, is_pr=False)[2]["ram_growth_unchecked"] == []
    # Growth that also needs the ceiling raised: one figure covers both.
    tall = {**ram_bud, "firmware": {"a": {"static_ram": 201_000}}}
    r = check(tall, sizes(850_000, ram=200_900), sizes(850_000, ram=199_000), "dev", frozenset(), ram_bud)
    assert [(n["rule"], n["needs"]) for n in r["needs_approval"]] == [("cap_raise", 1_000), ("pr_growth", 1_900)]
    assert r["approval_to_cover"]["static_ram"] == 1_900
    assert check(tall, sizes(850_000, ram=200_900), sizes(850_000, ram=199_000), "dev", frozenset(), ram_bud, ram_yes(1_900))["ok"]

    # JSON: no cap, only growth against the base.
    assert pr(now=sizes(850_000, js=150))["ok"]
    js = pr(now=sizes(850_000, js=151))
    assert len(js["errors"]) == 1 and "grew 51 B" in js["errors"][0]

    # JSON: every read under json_ceiling, or under its own json entry in
    # place of it, higher or lower.
    ceil_bud = {**budget, "json_ceiling": 120}
    assert pr(bud=ceil_bud, now=sizes(850_000, js=120))["ok"]
    over = pr(bud=ceil_bud, now=sizes(850_000, js=121))
    assert over["errors"] == ["x JSON documents (PSRAM on the panel) is 121 B, over its ceiling of 120 B by 1 B"], over
    assert over["host"]["x"]["json"]["cap"] == 120 and "| 121 | +21 | 120 |" in summary(over)
    own = {**ceil_bud, "host": {"x": {"heap": 20, "json": 140}}}
    assert pr(bud=own, now=sizes(850_000, js=140), base_bud=own)["ok"]
    assert "over its ceiling of 140 B" in pr(bud=own, now=sizes(850_000, js=141), base_bud=own)["errors"][0]
    tight = {**ceil_bud, "host": {"x": {"heap": 20, "json": 110}}}
    assert not pr(bud=tight, now=sizes(850_000, js=111), base_bud=tight)["ok"]
    assert pr(now=sizes(850_000, js=150))["host"]["x"]["json"]["cap"] is None

    # The release block can't be stretched in a change without approval.
    stretched = {**budget, "release": {"tag": "v1", "flash": {"a": 820_000}, "allowance_flash": 120_000}}
    assert [(n["rule"], n["needs"]) for n in pr(bud=stretched)["needs_approval"]] == \
        [("allowance_raise", 20_000), ("baseline_raise", 20_000)]
    # Moving the release block to another tag must match what CI measured on it.
    def retag(tag, flash=820_000, allow=100_000, measured=820_000, old_tag="v1"):
        bud = {**budget, "release": {"tag": tag, "flash": {"a": flash}, "allowance_flash": allow}}
        base_bud = {**budget, "release": {**budget["release"], "tag": old_tag}}
        rel = {"firmware": {"a": {"flash": measured}}} if measured is not None else None
        return check(bud, sizes(850_000), sizes(840_000), "dev", frozenset(), base_bud, None, rel)
    assert retag("v2026.12.0")["ok"]
    assert "not a release tag" in retag("v2")["errors"][0]
    assert "no Build run figures" in retag("v2026.12.0", measured=None)["errors"][0]
    assert "measured 810,000 B" in retag("v2026.12.0", measured=810_000)["errors"][0]
    assert "not newer" in retag("v2026.11.0", old_tag="v2026.12.0")["errors"][0]
    moved = retag("v2026.12.0", allow=120_000)
    assert [(n["rule"], n["needs"]) for n in moved["needs_approval"]] == [("allowance_raise", 20_000)] and not moved["ok"]

    # No base sections yet; no OTA slot anywhere.
    old = sizes(840_000)
    del old["sections"]
    assert pr(was=old)["variants"]["a"]["base_sections"] is False
    no_slot = sizes(850_000)
    del no_slot["ota_slot"]
    assert any("no OTA slot" in e for e in pr(now=no_slot)["errors"])
    assert pr(bud={**budget, "firmware": {"a": {"static_ram": 60, "ota_slot": slot}}}, now=no_slot)["ok"]

    # Missing builds and budgets.
    new = check(budget, {**sizes(1), "firmware": {"a": {"flash": 1, "static_ram": 1}, "b": {"flash": 1}}}, {}, "dev")
    assert len(new["errors"]) == 1 and "no budget" in new["errors"][0]
    gone = check(budget, {"host": sizes(1)["host"]}, {}, "dev")
    assert len(gone["errors"]) == 1 and "nothing measured" in gone["errors"][0]
    assert check(budget, {"host": sizes(1)["host"]}, {}, "dev", frozenset({"a"}))["ok"]
    # A base run that stopped after the host figures: not whole.
    assert missing(budget, {"host": {"x": {"heap": 3}}}) == ["firmware.a.static_ram"]
    assert missing({"firmware": {"a": {"static_ram": 1, "ota_slot": 5}}}, {"firmware": {"a": {"static_ram": 1}}}) == []
    assert seed({"host": {"x": {"json": 20000, "heap": 18}}}) == {"firmware": {}, "host": {"x": {"heap": 1042}}}
    assert release_baseline({"release": {"allowance_flash": 7}}, sizes(5), "v9")["release"] == \
        {"tag": "v9", "flash": {"a": 5}, "allowance_flash": 7}
    # A release lowers a ceiling more than 1 KB above use to use plus 1 KB, never
    # rises, and a cap with no figure stays.
    caps = {"firmware": {"a": {"static_ram": 173431}, "b": {"static_ram": 9}},
            "host": {"x": {"heap": 1100}, "y": {"heap": 5000}}}
    dev = {"firmware": {"a": {"static_ram": 155792}}, "host": {"x": {"heap": 80}, "y": {"heap": 1000}}}
    assert ratchet(caps, dev) == ["firmware.a.static_ram 173,431 -> 156,816", "host.y.heap 5,000 -> 2,024"]
    assert caps["firmware"]["b"]["static_ram"] == 9 and caps["host"]["x"]["heap"] == 1100
    assert ratchet({"firmware": {"a": {"static_ram": 156000}}}, dev) == []
    assert ratchet({"firmware": {"a": {"static_ram": 150000}}}, dev) == []
    rb = release_baseline({"release": {}, "firmware": {"a": {"static_ram": 173431}}}, sizes(5), "v9", dev)
    assert rb["firmware"]["a"]["static_ram"] == 156816
    # Dev figures that lack a build or a read stop the release step before it
    # writes anything, in place of leaving that ceiling where it was.
    both = lambda: {"release": {}, "firmware": {"a": {"static_ram": 173431}, "b": {"static_ram": 9}}, "host": {"y": {"heap": 5000}}}
    for short, names in ((dev, "firmware.b.static_ram"), ({}, "firmware.a.static_ram, firmware.b.static_ram, host.y.heap")):
        try:
            release_baseline(both(), sizes(5), "v9", short)
            raise AssertionError("a release baseline with figures missing went through")
        except SystemExit as e:
            assert f"--current has no figure for {names}," in str(e), e
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        kept = release_baseline(both(), sizes(5), "v9")
        release_baseline({"release": {}, "firmware": {"a": {"static_ram": 156000}}}, sizes(5), "v9", dev)
    assert kept["firmware"]["a"]["static_ram"] == 173431
    assert said.getvalue().splitlines() == ["no --current figures, so no RAM ceiling was lowered",
                                            "every RAM ceiling is within 1 KB of dev's use; none lowered"]
    # Dev over a ceiling is said at the release step, not found at the promotion.
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        release_baseline({"release": {}, "firmware": {"a": {"static_ram": 150000}}, "host": {"y": {"heap": 5000}}},
                         sizes(5), "v9", dev)
    assert said.getvalue().splitlines() == [
        "lowered host.y.heap 5,000 -> 2,024",
        "dev is over firmware.a.static_ram by 5,792 B (ceiling 150,000): the promotion fails until a change raises "
        "that ceiling with the owner's approval or gives the RAM back. If an earlier run here lowered it, start "
        "again from dev's firmware/budget.json: this never raises a ceiling"], said.getvalue()
    # A read over its ceiling is named too, and a json-only entry asks for no figure.
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        release_baseline({"release": {}, "firmware": {"a": {"static_ram": 156000}},
                          "host": {"y": {"heap": 900}, "z": {"json": 7}}}, sizes(5), "v9", dev)
    assert said.getvalue().startswith("dev is over host.y.heap by 100 B (ceiling 900)") and said.getvalue().count("\n") == 1
    assert "no base section figures yet" in summary(pr(was=old))

    with tempfile.TemporaryDirectory() as d:
        run = lambda *a: subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid", *a],
                                        cwd=d, check=True, capture_output=True)
        flow = lambda version, build, other="1": (f"env:\n  ESPHOME_VERSION: {version}\njobs:\n  build:\n    # one\n{build}\n\n"
                                                  f"  budget:\n    y: {other}\n")
        run("init", "-q", "-b", "dev")
        for path, text in ((WORKFLOW, flow("1", "    x: 1")), ("firmware/a.yaml", "1"), ("scripts/a.py", "1")):
            Path(d, path).parent.mkdir(parents=True, exist_ok=True)
            Path(d, path).write_text(text)
        run("add", "-A")
        run("commit", "-qm", "dev")
        for path, text, want in (("scripts/a.py", "2", False), (WORKFLOW, flow("1", "    # more\n\n    x: 1", "3"), False),
                                 (WORKFLOW, flow("2", "    x: 1"), True), (WORKFLOW, flow("2", "    x: 2"), True),
                                 (WORKFLOW, "jobs:\n", True), ("firmware/a.yaml", "2", True)):
            Path(d, path).write_text(text)
            run("commit", "-qam", path)
            assert image_changed("HEAD^", Path(d)) is want, (path, text)
        with contextlib.redirect_stdout(io.StringIO()) as said:
            assert image_changed("no-such-commit", Path(d)) is True
        assert "its growth counts" in said.getvalue()

    with tempfile.TemporaryDirectory() as d:
        Path(d, "one").mkdir()
        Path(d, "one", "a.json").write_text('{"firmware": {"a": {"flash": 1}}, "sections": {"a": {".x": 1}}}')
        Path(d, "b.json").write_text('{"firmware": {"b": {"flash": 2}}, "host": {"x": {"heap": 3}}}')
        assert load_sizes(Path(d)) == {"firmware": {"a": {"flash": 1}, "b": {"flash": 2}},
                                       "host": {"x": {"heap": 3}}, "sections": {"a": {".x": 1}}}
        build = Path(d, "build")
        build.mkdir()
        Path(build, "x.ota.bin").write_bytes(b"\0" * 123)
        Path(build, "x.elf").write_bytes(elf)
        Path(build, "x.factory.bin").write_bytes(fake_factory([(0x10, 4096)]))
        assert measure_firmware(build, "a") == {"firmware": {"a": {"flash": 123, "static_ram": 340}},
                                                "sections": {"a": section_sizes(elf)}, "ota_slot": {"a": 4096}}
    print("size_budget selftest ok")


def write(path: str, data: dict) -> None:
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(data, indent=2))


def main(argv: list) -> int:
    if argv[:1] == ["--selftest"]:
        selftest()
        return 0
    if argv[:1] == ["firmware"] and len(argv) == 4:
        write(argv[3], measure_firmware(Path(argv[1]), argv[2]))
        return 0
    if argv[:1] == ["host"] and len(argv) == 3:
        write(argv[2], {"host": json.loads(Path(argv[1]).read_text(encoding="utf-8"))})
        return 0
    if argv[:1] == ["check"] and len(argv) >= 2:
        return run_check(argv[1:])
    if argv[:1] == ["complete"] and len(argv) == 3:
        return run_complete(argv[1:])
    if argv[:1] == ["release-baseline"] and (len(argv) == 3 or (len(argv) == 5 and argv[3] == "--current")):
        return run_release_baseline(argv[1:])
    if argv[:1] == ["seed"] and len(argv) == 2:
        print(json.dumps(seed(load_sizes(Path(argv[1]))), indent=2))
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
