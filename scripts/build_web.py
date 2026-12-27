#!/usr/bin/env python3
"""Bundle the device web page: team table (from teams.h) + panels.js + app.js -> bundle.js.

ESPHome embeds a single js_include file, so the team list and the app are
concatenated here. bundle-demo.js is the same plus demo.js, for the demo
build only (firmware/pages/demo.yaml). Run after editing firmware/web/app.js,
panels.js or demo.js, regenerating components/gameday/teams.h or firmware/web/home_teams.json
(scripts/build_home_teams.py), and commit both bundles.

A league that is off (components/gameday/league_switches.h) is left out: its
LEAGUES row, its teams, and anything in app.js between `// #if NAME` and
`// #endif` (`// #if PLL || NLL` keeps it when either is on). The build stops
when an off league is still named in what's left.

    build_web.py               write both bundles
    build_web.py --selftest    test the leaving out, no writes
"""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "components" / "gameday"))
from leagues_table import leagues as league_rows, switches  # noqa: E402

TEAMS_H = ROOT / "components" / "gameday" / "teams.h"
APP_JS = ROOT / "firmware" / "web" / "app.js"
# Finds the other panels on the network, for app.js to list.
PANELS_JS = ROOT / "firmware" / "web" / "panels.js"
BUNDLE = ROOT / "firmware" / "web" / "bundle.js"
DEMO_JS = ROOT / "firmware" / "web" / "demo.js"
DEMO_BUNDLE = ROOT / "firmware" / "web" / "bundle-demo.js"

TEAM_RE = re.compile(r'\{League::(\w+),\s*(\d+),\s*"([^"]*)",\s*"([^"]*)",\s*(\d+)\}')
# One row of app.js's LEAGUES table, the fields it copies from leagues.h.
JS_LEAGUE_RE = re.compile(r'^\s*(\w+): \{ prefix: "([^"]*)",.*?path: "([^"]*)", logo: "([^"]*)", byId: (true|false)', re.M)
# `// #if NAME || NAME` and `// #endif`, alone on a line.
MARK_RE = re.compile(r"^\s*// #(?:(if)|endif)\b(.*)$")
TZ_H = ROOT / "components" / "gameday" / "timezones.h"
TZ_RE = re.compile(r'\{"([^"]+)",\s*"([^"]+)",\s*"([^"]+)"\}')
# A playlist's colors and icons (playlists.h kListColors, kListIcons).
PLAYLISTS_H = ROOT / "components" / "gameday" / "playlists.h"
# The home teams table setup offers from (scripts/build_home_teams.py).
HOME_JSON = ROOT / "firmware" / "web" / "home_teams.json"
COLOR_RE = re.compile(r'\{"(\w+)",\s*0x([0-9A-Fa-f]{6})\}')
ICON_RE = re.compile(r'\{"(\w+)",\s*\{((?:\s*GD_ROW\("[.#]{11}"\),?)+)\}\}')
ROW_RE = re.compile(r'GD_ROW\("([.#]{11})"\)')


def check_leagues(leagues, app_js):
    """app.js keeps its own copy of the leagues.h table. Stop the build when
    they differ, because a mismatch otherwise only shows as a broken logo or
    scoreboard URL on the device page."""
    want = {r["key"]: (r["prefix"], r["path"], r["logo_dir"], r["logo_by_id"]) for r in leagues}
    have = {key: (prefix, path, logo, by_id == "true") for key, prefix, path, logo, by_id in JS_LEAGUE_RE.findall(app_js)}
    for key in sorted(set(want) | set(have)):
        if want.get(key) != have.get(key):
            raise SystemExit(f"app.js LEAGUES.{key} is {have.get(key)}, leagues.h says {want.get(key)}")


def without_off(app_js, on):
    """app.js with only the leagues in `on` ({"NFL": True, ...})."""
    out, cond = [], None
    for n, line in enumerate(app_js.splitlines(keepends=True), 1):
        m = MARK_RE.match(line)
        if m and m.group(1):  # #if
            names = [x.strip() for x in m.group(2).split("||")]
            if cond is not None or any(x not in on for x in names):
                raise SystemExit(f"app.js:{n}: #if takes names in league_switches.h, joined by ||, and doesn't nest")
            cond = any(on[x] for x in names)
        elif m:
            if cond is None or m.group(2).strip():
                raise SystemExit(f"app.js:{n}: an #endif with no #if, or with text after it")
            cond = None
        elif cond is not False:
            row = JS_LEAGUE_RE.match(line)
            if not row or on.get(row.group(1).upper(), True):
                out.append(line)
    if cond is not None:
        raise SystemExit("app.js: an #if with no #endif")
    text = "".join(out)
    for name in sorted(k for k, v in on.items() if not v):
        left = re.search(rf"\b{name}\b", text, re.I)
        if left:
            line = text[text.rfind("\n", 0, left.start()) + 1:].split("\n", 1)[0].strip()
            raise SystemExit(f"{name} is off but the page still has it; put it in // #if {name}:\n  {line[:200]}")
    return text


def selftest():
    on = {"NFL": True, "PLL": False, "NLL": False}
    row = '    %s: { prefix: "X", tab: "X", name: "X", path: "a/b", logo: "x", byId: true, scan: "" },\n'
    page = "a\n" + row % "nfl" + row % "pll" + "  // #if PLL || NLL\nlacrosse\n  // #endif\n// #if NFL || PLL\nfootball\n// #endif\nb\n"
    assert without_off(page, on) == "a\n" + row % "nfl" + "football\nb\n"
    assert without_off(page, dict.fromkeys(on, True)) == "a\n" + row % "nfl" + row % "pll" + "lacrosse\nfootball\nb\n"
    for bad, words in (("// #if XFL\n// #endif\n", "names in league_switches.h"),
                       ("// #if NFL\n// #if PLL\n// #endif\n// #endif\n", "doesn't nest"),
                       ("// #if NFL\n", "no #endif"), ("// #endif\n", "no #if"),
                       ('const PRO = ["nfl", "pll"];\n', "PLL is off but the page still has it")):
        try:
            without_off(bad, on)
        except SystemExit as ex:
            assert words in str(ex), f"stopped with {ex}, want {words!r}"
        else:
            raise AssertionError(f"didn't stop: {bad!r}")
    print("build_web selftest: ok")


def list_looks():
    """The colors and pixel icons a playlist can have, from playlists.h, so
    the device page draws what the panel draws."""
    text = PLAYLISTS_H.read_text(encoding="utf-8")
    colors_at = text.index("kListColors[kListColorCount] = {")
    colors = [[k, "#" + v.lower()] for k, v in COLOR_RE.findall(text[colors_at:text.index("};", colors_at)])]
    icons_at = text.index("kListIcons[kListIconCount] = {")
    icons = [[k, ROW_RE.findall(rows)] for k, rows in ICON_RE.findall(text[icons_at:text.index("#undef GD_ROW", icons_at)])]
    count = lambda name: int(re.search(name + r" = (\d+);", text).group(1))
    if len(colors) != count("kListColorCount") or len(icons) != count("kListIconCount") or any(len(r) != 11 for _, r in icons):
        raise SystemExit("playlists.h: couldn't read every color and icon")
    return {"colors": colors, "icons": icons}


def slim(js):
    """The panel stores this gzipped in flash, where the comments take about 30 KB
    and the indentation 5 KB. Both stay in the sources; the license lines stay in
    both. No string or template in the sources has a line that starts with //, and
    the templates that span lines are HTML, where indentation doesn't show."""
    js = re.sub(r"(?m)^[ \t]*//(?!.*(?:SPDX-License|Copyright)).*\n", "", js)
    return re.sub(r"(?m)^[ \t]+", "", js)


def main():
    app_js = APP_JS.read_text(encoding="utf-8")
    check_leagues(league_rows(off=True), app_js)
    app_js = without_off(app_js, switches())
    keys = {r["league"]: r["key"] for r in league_rows()}
    table = TEAM_RE.findall(TEAMS_H.read_text(encoding="utf-8"))
    basketball = {tid: [abbr, name] for league, tid, abbr, name, _g in table if league == "MCBB" and league in keys}
    rows = []
    for league, tid, abbr, name, group in table:
        if league in ("CBASE", "CSOFT") and league in keys:
            # The school's number too, and only that where men's basketball
            # has the same letters and name: app.js fills them in.
            named = [] if basketball.get(group) == [abbr, name] else [abbr, name]
            rows.append([keys[league], int(tid), *named, int(group)])
        elif league in keys:
            rows.append([keys[league], int(tid), abbr, name])
    if len(rows) < 100:
        raise SystemExit("teams.h looks truncated")
    header = "// Generated by scripts/build_web.py from teams.h, playlists.h, home_teams.json, panels.js and app.js. Do not edit.\n"
    teams = "const TEAMS=" + json.dumps(rows, separators=(",", ":"), ensure_ascii=False) + ";\n"
    tz_text = "\n".join(ln for ln in TZ_H.read_text(encoding="utf-8").splitlines() if not ln.lstrip().startswith("//"))
    tzs = [[name, iana] for name, _posix, iana in TZ_RE.findall(tz_text)]
    if not tzs:
        raise SystemExit("timezones.h has no entries")
    tz = "const TZS=" + json.dumps(tzs, separators=(",", ":")) + ";\n"
    looks = "const LIST_LOOKS=" + json.dumps(list_looks(), separators=(",", ":")) + ";\n"
    home = json.loads(HOME_JSON.read_text(encoding="utf-8"))
    home.pop("about")  # the page has its own copy of the lookup the about describes
    home = "const HOME=" + json.dumps(home, separators=(",", ":"), ensure_ascii=False) + ";\n"
    page = header + teams + tz + looks + home + slim(PANELS_JS.read_text(encoding="utf-8") + "\n" + app_js)
    BUNDLE.write_text(page, encoding="utf-8", newline="\n")
    print(f"wrote {BUNDLE} ({BUNDLE.stat().st_size} bytes, {len(rows)} teams)")
    demo = page.replace("panels.js and app.js", "panels.js, app.js and demo.js", 1)
    DEMO_BUNDLE.write_text(demo + "\n" + slim(DEMO_JS.read_text(encoding="utf-8")), encoding="utf-8", newline="\n")
    print(f"wrote {DEMO_BUNDLE} ({DEMO_BUNDLE.stat().st_size} bytes)")


if __name__ == "__main__":
    selftest() if "--selftest" in sys.argv[1:] else main()
