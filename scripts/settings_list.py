#!/usr/bin/env python3
"""Every setting and screen the panel has, in one file the apps read:
tests/fixtures/api/settings_list.json.

The fixtures beside it each cover one route (set_forms.json the values
/gameday/set takes, settings.json the backup, entities.json the ESPHome
entities, actions.json the /gameday/action verbs). This file puts the parts an
owner sets in one place, with the day each one first appeared on dev:

  screens   Showing's options, in the panel's order (Select Page)
  settings  every /gameday/set parameter: the values the panel takes
            ("values") and refuses ("refused") from set_forms.json, its
            "form", whether it is in the settings backup and the state
  actions   every /gameday/action verb
  gone      a setting, action or screen dev no longer has, and the day it went
  device_page_skips
            a setting, action or screen the device page leaves out on
            purpose, with the reason (hand-kept)

Each entry carries "since", the day it reached dev. The phone apps' CI reads
dev's copy of this file and fails once an entry has been on dev for a few
days and the app's own copy of the fixtures still lacks it, or still has one
that is gone. So a new or renamed setting can't stay missing from an app.

  python3 scripts/settings_list.py check     the file matches the fixtures, and
                                             app.js uses every entry (make -C tests)
  python3 scripts/settings_list.py write     rewrite it from the fixtures: new
                                             entries get the day git first shows
                                             them (or today), gone ones move to gone
  python3 scripts/settings_list.py --selftest

The check fails when the fixtures name an entry the file lacks, the file names
one the fixtures lack, an entry's values differ from set_forms.json, or
firmware/web/app.js never uses an entry that device_page_skips doesn't list.
"""
import datetime as dt
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
API = REPO / "tests/fixtures/api"
LIST = API / "settings_list.json"
APP_JS = REPO / "firmware/web/app.js"
SHOWING = "select/Select Page"
ABOUT = [
    "Every setting and screen the panel has. Written by scripts/settings_list.py from the",
    "fixtures beside it; only device_page_skips is kept by hand. since: the day it reached dev.",
    "The phone apps' CI fails once an entry is a few days old on dev and the app's copy lacks it.",
]


def load(name, api=API):
    return json.loads((api / name).read_text(encoding="utf-8"))


def from_fixtures(api=API):
    """(screens, settings, actions) as the fixtures have them today, without dates."""
    forms = load("set_forms.json", api)
    backup = set(load("settings.json", api))
    state = set(load("state.json", api))
    settings = {}
    for k in load("set_params.json", api):
        f = forms.get(k, {})
        e = {"form": f.get("form", ""), "values": f.get("ok", [])}
        if f.get("bad"):
            e["refused"] = f["bad"]
        e["backup"], e["state"] = k in backup, k in state
        settings[k] = e
    screens = list(load("entities.json", api).get(SHOWING, []))
    actions = list(load("actions.json", api))
    return screens, settings, actions


def first_seen(needle, files, root=REPO):
    """The day git first shows `needle` in one of `files` (YYYY-MM-DD), or None."""
    days = []
    for f in files:
        try:
            out = subprocess.run(["git", "log", "--reverse", "--format=%as", "-S", needle, "--", f],
                                 cwd=root, capture_output=True, text=True, timeout=60).stdout.split()
        except (OSError, subprocess.SubprocessError):
            out = []
        days += out[:1]
    return min(days) if days else None


def build(old, fixtures, today, seen=None):
    """The new file from the old one (or {}) and the fixtures. `seen(kind, key)` finds a new
    entry's first day; without it, or when it finds none, a new entry gets today."""
    screens, settings, actions = fixtures
    old_s = old.get("screens", {})
    old_set = old.get("settings", {})
    old_a = old.get("actions", {})
    gone = dict(old.get("gone", {}))

    def since(kind, key, prev):
        if key in prev:
            return prev[key] if isinstance(prev[key], str) else prev[key].get("since", today)
        return (seen(kind, key) if seen else None) or today

    out = {"about": ABOUT}
    out["screens"] = {n: since("screen", n, old_s) for n in screens}
    out["settings"] = {k: {"since": since("setting", k, old_set), **e} for k, e in settings.items()}
    out["actions"] = {a: {"since": since("action", a, old_a)} for a in actions}
    for kind, prev, now in (("screen", old_s, out["screens"]), ("setting", old_set, out["settings"]),
                            ("action", old_a, out["actions"])):
        for k in prev:
            if k not in now:
                gone[f"{kind}:{k}"] = today
        for k in now:
            gone.pop(f"{kind}:{k}", None)  # back again
    out["gone"] = dict(sorted(gone.items()))
    out["device_page_skips"] = old.get("device_page_skips", {})
    return out


def render(doc):
    """JSON with one line per entry, so a diff shows the entry that changed."""
    def one(v):
        return json.dumps(v, ensure_ascii=False)

    def block(name, d, last=False):
        lines = [f'  "{name}": {{']
        items = list(d.items())
        for i, (k, v) in enumerate(items):
            lines.append(f"    {one(k)}: {one(v)}" + ("," if i < len(items) - 1 else ""))
        lines.append("  }" + ("" if last else ","))
        return lines if items else [f'  "{name}": {{}}' + ("" if last else ",")]

    lines = ["{", f'  "about": {one(doc["about"])},']
    lines += block("screens", doc["screens"])
    lines += block("settings", doc["settings"])
    lines += block("actions", doc["actions"])
    lines += block("gone", doc["gone"])
    lines += block("device_page_skips", doc["device_page_skips"], last=True)
    return "\n".join(lines + ["}"]) + "\n"


def uses(src, word, quoted=False):
    if quoted:
        return f'"{word}"' in src or f"'{word}'" in src
    return re.search(r"(?<![A-Za-z0-9_])" + re.escape(word) + r"(?![A-Za-z0-9_])", src) is not None


def problems(doc, fixtures, app_js):
    """What's wrong with `doc` against the fixtures and the device page's source."""
    bad = []
    screens, settings, actions = fixtures
    for kind, have, want in (("screen", list(doc.get("screens", {})), screens),
                             ("setting", list(doc.get("settings", {})), list(settings)),
                             ("action", list(doc.get("actions", {})), actions)):
        for k in want:
            if k not in have:
                bad.append(f"the fixtures have the {kind} {k!r}, settings_list.json doesn't")
        for k in have:
            if k not in want:
                bad.append(f"settings_list.json has the {kind} {k!r}, the fixtures don't")
        if kind == "screen" and have != want and set(have) == set(want):
            bad.append(f"screens are in another order than Select Page's: {want}")
    for k, e in doc.get("settings", {}).items():
        f = settings.get(k)
        if f is None:
            continue
        for field in ("form", "values", "refused", "backup", "state"):
            if e.get(field) != f.get(field):
                bad.append(f"setting {k!r}: {field} is {e.get(field)!r}, the fixtures say {f.get(field)!r}")
    for section in ("screens", "settings", "actions"):
        for k, v in doc.get(section, {}).items():
            day = v if isinstance(v, str) else v.get("since")
            try:
                dt.date.fromisoformat(day)
            except (TypeError, ValueError):
                bad.append(f"{section} {k!r} has no since day (YYYY-MM-DD)")
    skips = doc.get("device_page_skips", {})
    for kind, names, quoted in (("screen", screens, True), ("setting", list(settings), False),
                                ("action", actions, False)):
        for k in names:
            used = uses(app_js, k, quoted)
            if not used and k not in skips:
                bad.append(f"the device page never uses the {kind} {k!r}: add it to firmware/web/app.js, "
                           "or to device_page_skips with the reason")
            if used and k in skips:
                bad.append(f"device_page_skips lists {k!r}, which the device page uses now: take it out")
    for k, why in skips.items():
        if k not in screens and k not in settings and k not in actions:
            bad.append(f"device_page_skips lists {k!r}, which the panel doesn't have")
        elif not str(why).strip():
            bad.append(f"device_page_skips {k!r} has no reason")
    return bad


def git_seen(kind, key):
    if kind == "screen":
        return first_seen(f'"{key}"', ["tests/fixtures/api/entities.json"])
    if kind == "action":
        return first_seen(f'"{key}"', ["tests/fixtures/api/actions.json"])
    return first_seen(f'"{key}"', ["tests/fixtures/api/set_params.json", "tests/fixtures/api/set_forms.json"])


def main(argv):
    if argv[1:2] == ["--selftest"]:
        return selftest()
    cmd = argv[1] if len(argv) > 1 else "check"
    old = json.loads(LIST.read_text(encoding="utf-8")) if LIST.exists() else {}
    fixtures = from_fixtures()
    if cmd == "write":
        doc = build(old, fixtures, dt.date.today().isoformat(), git_seen)
        LIST.write_text(render(doc), encoding="utf-8")
        print(f"wrote {LIST.relative_to(REPO)}: {len(doc['screens'])} screens, {len(doc['settings'])} settings, "
              f"{len(doc['actions'])} actions, {len(doc['gone'])} gone")
        bad = problems(doc, fixtures, APP_JS.read_text(encoding="utf-8"))
    elif cmd == "check":
        if not old:
            print("tests/fixtures/api/settings_list.json is missing: run python3 scripts/settings_list.py write")
            return 1
        bad = problems(old, fixtures, APP_JS.read_text(encoding="utf-8"))
        if not bad and render(old) != LIST.read_text(encoding="utf-8"):
            bad.append("settings_list.json isn't in the script's layout: run python3 scripts/settings_list.py write")
    else:
        print(__doc__)
        return 2
    for b in bad:
        print("settings_list:", b)
    if bad and cmd == "check":
        print("Run python3 scripts/settings_list.py write after changing the fixtures, then check again.")
    return 1 if bad else 0


def selftest():
    fails = 0

    def check(name, got, want):
        nonlocal fails
        ok = got == want
        fails += not ok
        print(("ok   " if ok else "FAIL ") + name + ("" if ok else f": got {got!r}, want {want!r}"))

    with tempfile.TemporaryDirectory() as tmp:
        api = Path(tmp)
        files = {"set_params.json": ["mode", "town"],
                 "set_forms.json": {"mode": {"form": "4 or 5", "ok": ["4", "5"], "bad": ["6"]},
                                    "town": {"form": "a place", "ok": ["Dallas"]}},
                 "settings.json": {"schema": 1, "mode": 4}, "state.json": {"mode": 4, "town": ""},
                 "entities.json": {SHOWING: ["Clock", "Scoreboard"]}, "actions.json": ["refresh"]}
        for n, v in files.items():
            (api / n).write_text(json.dumps(v))
        fx = from_fixtures(api)
        check("fixtures read", fx[1]["mode"], {"form": "4 or 5", "values": ["4", "5"], "refused": ["6"],
                                                 "backup": True, "state": True})
        check("no refused key when none", "refused" in fx[1]["town"], False)
        doc = build({}, fx, "2026-12-16", lambda kind, k: "2026-10-01" if k == "mode" else None)
        check("git day kept", doc["settings"]["mode"]["since"], "2026-10-01")
        check("today when git has none", doc["settings"]["town"]["since"], "2026-12-16")
        app = 'set("mode", 4); set("town", t); act("refresh"); pages = ["Clock", "Scoreboard"];'
        check("clean", problems(doc, fx, app), [])
        check("page leaves one out", problems(doc, fx, app.replace('"town"', '"towns"')),
              ["the device page never uses the setting 'town': add it to firmware/web/app.js, "
               "or to device_page_skips with the reason"])
        doc["device_page_skips"] = {"town": "kept on the phone apps only"}
        check("skip with a reason", problems(doc, fx, app.replace('"town"', '"towns"')), [])
        check("stale skip", problems(doc, fx, app),
              ["device_page_skips lists 'town', which the device page uses now: take it out"])
        doc["device_page_skips"] = {}
        # A rename on dev: town -> place.
        fx2 = (fx[0], {"mode": fx[1]["mode"], "place": fx[1]["town"]}, fx[2])
        got = problems(doc, fx2, app)
        check("rename caught", got[:2], ["the fixtures have the setting 'place', settings_list.json doesn't",
                                         "settings_list.json has the setting 'town', the fixtures don't"])
        doc2 = build(doc, fx2, "2026-12-20")
        check("new name dated", doc2["settings"]["place"]["since"], "2026-12-20")
        check("old name gone", doc2["gone"], {"setting:town": "2026-12-20"})
        check("kept day", doc2["settings"]["mode"]["since"], "2026-10-01")
        doc3 = build(doc2, fx, "2026-12-21")
        check("back again leaves gone", doc3["gone"], {"setting:place": "2026-12-21"})
        bad_vals = json.loads(json.dumps(doc))
        bad_vals["settings"]["mode"]["values"] = ["4"]
        check("values differ", problems(bad_vals, fx, app),
              ["setting 'mode': values is ['4'], the fixtures say ['4', '5']"])
        check("screen order", problems(dict(doc, screens={"Scoreboard": "x", "Clock": "x"}), fx, app)[0],
              "screens are in another order than Select Page's: ['Clock', 'Scoreboard']")
        nodate = json.loads(json.dumps(doc))
        nodate["actions"]["refresh"] = {}
        check("missing since", problems(nodate, fx, app), ["actions 'refresh' has no since day (YYYY-MM-DD)"])
        check("render round trip", json.loads(render(doc3)), doc3)
    # The real file, when this checkout has one.
    if LIST.exists():
        check("this repo's file passes", problems(json.loads(LIST.read_text(encoding="utf-8")), from_fixtures(),
                                                  APP_JS.read_text(encoding="utf-8")), [])
    print("all passed" if not fails else f"{fails} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
