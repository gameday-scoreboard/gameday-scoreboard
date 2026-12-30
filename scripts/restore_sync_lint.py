"""YAML values that survive a restart but not a power cut.

ESPHome keeps a restored value (restore_value on a global, number, text or
select; restore_mode RESTORE_* on a switch or light) in RAM and writes it to
flash from a 60 s timer, or at a clean shutdown. A bench "restart" (the
Restart button, esphome upload) is a clean shutdown, so it always finds the
value. An owner who unplugs the panel within the minute loses it. The
firmware's rule since v2026.10.2 is "saved the moment you change them":
the component's own setters call sync_prefs_(), and YAML entities call
id(gameday_ctl).sync_soon() when they change (Scroll Speed, the light), or
sync_pick() for a global, which waits out the global's own 1 s poll first.

This lint finds restored YAML values with no sync: an entity whose block has
no sync_soon()/sync_pick()/sync_prefs, or a global assigned in a lambda that
neither calls sync_pick() nor starts a script that waits a second and syncs.
A sync_soon() there runs before the global's poll, so it writes the old value.

  python3 scripts/restore_sync_lint.py <repo dir>   exit 1 when any are found
  python3 scripts/restore_sync_lint.py --selftest
"""

import re
import sys
import tempfile
from pathlib import Path

RESTORES = re.compile(r"^\s*(restore_value:\s*(yes|true|True)|restore_mode:\s*RESTORE\w*)\s*$")
SYNC = re.compile(r"sync_soon\(\)|sync_pick\(\)|sync_prefs_?\(\)|global_preferences->sync\(\)")

DELAY = re.compile(r"^\s*(?:-\s+)?delay:\s*(\d+(?:\.\d+)?)\s*(ms|s|min)\b")
PICK = re.compile(r"(\.|->)sync_pick\(\)")
# Text that runs nothing: a string (not a lambda written in double quotes), a C++ comment, a YAML comment.
NOT_CODE = re.compile(r'(?<!lambda: )"(?:\\.|[^"\\\n])*"|/\*.*?\*/|//[^\n]*|(?:^|(?<=\s))#[^\n]*', re.S)


def indent(s):
    return len(s) - len(s.lstrip(" "))


def syncs_after_poll(script):
    """Every sync in the script lands 1 s or later: past the poll that saves a restored global.

    sync_pick() waits that long itself; any other sync needs a wait before it. Only a wait the sync always
    follows counts, so one inside an if: that ended before the sync, or in its other branch, doesn't.
    """
    ms = {"ms": 1, "s": 1000, "min": 60000}
    found = False
    waits = []  # indents of the long waits passed so far, in blocks still open
    for ln in script:
        # At the wait's own indent, another "- " is the next step; a key (else:) starts another branch.
        step = ln.lstrip().startswith("- ")
        waits = [w for w in waits if w < indent(ln) or (step and w == indent(ln))]
        if SYNC.search(ln):
            if not waits and not PICK.search(ln):
                return False
            found = True
        m = DELAY.match(ln)
        if m and float(m.group(1)) * ms[m.group(2)] >= 1000:
            waits.append(indent(ln))
    return found


def item_block(lines, i):
    """The list item ('- ...') that holds line i: (start, end) line indexes."""
    want = indent(lines[i])
    s = i
    while s > 0 and not (lines[s].lstrip().startswith("- ") and indent(lines[s]) < want):
        s -= 1
    base = indent(lines[s])
    e = s + 1
    while e < len(lines) and (not lines[e].strip() or indent(lines[e]) > base):
        e += 1
    return s, e


def section_of(lines, s):
    """The top-level key (globals:, number:, ...) above line s."""
    for k in range(s, -1, -1):
        if re.match(r"^[a-z_]+:\s*$", lines[k]):
            return lines[k].strip().rstrip(":")
    return "?"


def lambdas(text):
    """Every lambda body (block scalar or quoted one-liner) in a YAML file."""
    out = []
    lines = text.splitlines()
    for i, ln in enumerate(lines):
        m = re.match(r"^(\s*)-?\s*lambda:\s*(.*)$", ln)
        if not m:
            continue
        rest = m.group(2).strip()
        if rest.startswith("|") or rest.startswith(">"):
            base = indent(ln)
            j = i + 1
            while j < len(lines) and (not lines[j].strip() or indent(lines[j]) > base):
                j += 1
            out.append("\n".join(lines[i + 1:j]))
        else:
            out.append(rest)
    return out


def check(root):
    """Every restored YAML value under root/firmware with no flash write."""
    # A local build leaves ESPHome's copies of remote packages under firmware/.esphome; CI's
    # checkout has none, and they aren't this repo's YAML.
    files = sorted(p for p in (root / "firmware").rglob("*.yaml")
                   if ".esphome" not in p.relative_to(root).parts)
    texts = {p: p.read_text(encoding="utf-8") for p in files}
    all_lambdas = [lb for t in texts.values() for lb in lambdas(t)]
    # A script whose steps sync counts as a sync where it is started.
    sync = SYNC
    syncing_scripts = []
    late_scripts = []
    for t in texts.values():
        lines = t.splitlines()
        for i, ln in enumerate(lines):
            m = re.match(r"^\s*-\s*id:\s*(\w+)\s*$", ln)
            if m and section_of(lines, i) == "script":
                base, e = indent(ln), i + 1
                while e < len(lines) and (not lines[e].strip() or indent(lines[e]) > base):
                    e += 1
                body = [b for b in NOT_CODE.sub("", "\n".join(lines[i:e])).split("\n") if b.strip()]
                if sync.search("\n".join(body)):
                    syncing_scripts.append(m.group(1))
                    if syncs_after_poll(body):
                        late_scripts.append(m.group(1))

    def or_started(pattern, scripts):
        return re.compile("|".join([pattern] + [r"id\(" + s + r"\)\.execute\(\)|script\.execute:\s*" + s + r"\b"
                                                for s in scripts]))

    sync = or_started(SYNC.pattern, syncing_scripts)
    global_sync = or_started(r"sync_pick\(\)", late_scripts)
    found = []
    for p, t in texts.items():
        lines = t.splitlines()
        for i, ln in enumerate(lines):
            if not RESTORES.match(ln):
                continue
            s, e = item_block(lines, i)
            block = "\n".join(lines[s:e])
            idm = re.search(r"^\s*-?\s*id:\s*(\w+)", block, re.M)
            eid = idm.group(1) if idm else "?"
            sec = section_of(lines, s)
            if sec == "globals":
                writes = [lb for lb in all_lambdas if re.search(r"id\(" + re.escape(eid) + r"\)\s*=[^=]", lb)]
                missing = sum(1 for lb in writes if not global_sync.search(lb))
                ok = bool(writes) and not missing
                why = f"{len(writes)} lambda(s) assign it, {missing} without a sync that waits for its poll"
            else:
                ok = bool(sync.search(block))
                why = "its block has no sync_soon()"
            if not ok:
                found.append(f"{p.relative_to(root).as_posix()}:{i + 1}: {sec} {eid} restores its value but {why}; "
                             "a power cut within 60 s of a change loses it")
    return found


SELFTEST = {
    # A restored number that never syncs: caught.
    "bad_entity": ("number:\n  - platform: template\n    id: n1\n    restore_value: yes\n"
                   "    set_action:\n      - lambda: 'x = 1;'\n", 1),
    # The same number syncing in its block: passes.
    "good_entity": ("number:\n  - platform: template\n    id: n1\n    restore_value: yes\n"
                    "    set_action:\n      - lambda: 'id(gameday_ctl).sync_soon();'\n", 0),
    # A restored global set in a lambda with no sync: caught.
    "bad_global": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                   "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true;'\n", 1),
    # The same global, synced before its poll has seen the new value: caught.
    "early_global": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                     "interval:\n  - interval: 1s\n    then:\n"
                     "      - lambda: 'id(g1) = true; id(gameday_ctl).sync_soon();'\n", 1),
    # The same, through a script that doesn't wait long enough: caught.
    "early_script": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                     "script:\n  - id: s1\n    then:\n      - delay: 500ms\n"
                     "      - lambda: 'id(gameday_ctl).sync_soon();'\n"
                     "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 1),
    # The same, through a script that syncs first and waits afterwards: caught.
    "sync_then_wait": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                       "script:\n  - id: s1\n    then:\n"
                       "      - lambda: 'id(gameday_ctl).sync_soon();'\n"
                       "      - delay: 1100ms\n"
                       "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 1),
    # The same, with the wait only in a comment: caught.
    "commented_wait": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                       "script:\n  - id: s1\n    then:\n"
                       "      # - delay: 2s\n"
                       "      - lambda: 'id(gameday_ctl).sync_soon();'\n"
                       "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 1),
    # The same, with the wait in a branch that ends before the sync: caught.
    "branch_wait": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                    "script:\n  - id: s1\n    then:\n"
                    "      - if:\n          condition:\n            lambda: 'return x;'\n"
                    "          then:\n            - delay: 2s\n"
                    "      - lambda: 'id(gameday_ctl).sync_soon();'\n"
                    "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 1),
    # The wait in then:, the sync in else:, in a list written at its key's own indent: caught.
    "else_sync": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                  "script:\n  - id: s1\n    then:\n"
                  "      - if:\n          condition:\n            lambda: 'return x;'\n"
                  "          then:\n          - delay: 2s\n"
                  "          else:\n          - lambda: 'id(gameday_ctl).sync_soon();'\n"
                  "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 1),
    # The sync before the wait, and one named in a comment after it: caught.
    "trailing_comment": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                         "script:\n  - id: s1\n    then:\n"
                         "      - lambda: 'id(gameday_ctl).sync_soon();'\n"
                         "      - delay: 1100ms  # then sync_soon()\n"
                         "      - lambda: 'x = 1;'  # not sync_soon()\n"
                         "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 1),
    # A script that calls sync_pick(), which waits by itself: passes.
    "script_pick": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                    "script:\n  - id: s1\n    then:\n"
                    "      - lambda: 'id(gameday_ctl).sync_pick();'\n"
                    "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 0),
    # sync_pick() only in a C++ comment: caught.
    "pick_commented": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                       "script:\n  - id: s1\n    then:\n"
                       "      - lambda: 'x = 1;/* id(gameday_ctl).sync_pick(); */// id(gameday_ctl).sync_pick();'\n"
                       "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 1),
    # sync_pick() only in a logged message: caught.
    "pick_logged": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                    "script:\n  - id: s1\n    then:\n"
                    "      - lambda: 'ESP_LOGD(\"t\", \"id(gameday_ctl).sync_pick()\");'\n"
                    "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 1),
    # One branch syncs late, the other too early: caught.
    "mixed_branches": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                       "script:\n  - id: s1\n    then:\n"
                       "      - if:\n          condition:\n            lambda: 'return x;'\n"
                       "          then:\n            - lambda: 'id(gameday_ctl).sync_pick();'\n"
                       "          else:\n            - lambda: 'id(gameday_ctl).sync_soon();'\n"
                       "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 1),
    # A comment marker inside a logged message hides nothing: passes.
    "marker_in_string": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                         "script:\n  - id: s1\n    then:\n"
                         "      - delay: 1100ms\n"
                         "      - lambda: 'ESP_LOGD(\"t\", \"a # b // c\"); id(gameday_ctl).sync_soon();'\n"
                         "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 0),
    # A lambda written in double quotes is code: passes.
    "double_quoted": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                      "script:\n  - id: s1\n    then:\n"
                      "      - delay: 1100ms\n"
                      "      - lambda: \"id(gameday_ctl).sync_soon();\"\n"
                      "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 0),
    # A wait before the branch that syncs: passes.
    "wait_then_branch": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                         "script:\n  - id: s1\n    then:\n"
                         "      - delay: 2s\n"
                         "      - if:\n          condition:\n            lambda: 'return x;'\n"
                         "          then:\n            - lambda: 'id(gameday_ctl).sync_soon();'\n"
                         "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 0),
    # The same global, synced through a script that waits out the poll: passes.
    "good_global": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                    "script:\n  - id: s1\n    then:\n      - delay: 1100ms\n"
                    "      - lambda: 'id(gameday_ctl).sync_soon();'\n"
                    "interval:\n  - interval: 1s\n    then:\n      - lambda: 'id(g1) = true; id(s1).execute();'\n", 0),
    # The same global, synced by the component past its poll: passes.
    "good_pick": ("globals:\n  - id: g1\n    type: bool\n    restore_value: yes\n"
                  "interval:\n  - interval: 1s\n    then:\n"
                  "      - lambda: 'id(g1) = true; id(gameday_ctl).sync_pick();'\n", 0),
    # The bad number again, in the copy of a remote package a local build leaves: not ours, skipped.
    "esphome_copy": ("number:\n  - platform: template\n    id: n1\n    restore_value: yes\n"
                     "    set_action:\n      - lambda: 'x = 1;'\n", 0, ".esphome/packages/0a1b/t.yaml"),
}


def selftest():
    bad = 0
    for name, (yaml, want, *where) in SELFTEST.items():
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "firmware" / (where[0] if where else "t.yaml")
            path.parent.mkdir(parents=True)
            path.write_text(yaml, encoding="utf-8")
            got = len(check(Path(d)))
        print(f"{'ok ' if got == want else 'BAD'}  {name}: {got} found, want {want}")
        bad += got != want
    return 1 if bad else 0


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    found = check(Path(sys.argv[1]))
    for f in found:
        print(f)
    print(f"{len(found)} restored YAML value(s) without a flash write")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
