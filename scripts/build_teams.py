#!/usr/bin/env python3
"""Regenerate components/gameday/teams.h from ESPN.

Run this at release time. The header is committed so firmware builds never
need network access.

    build_teams.py                 rebuild NFL and college football
    build_teams.py --league mlb    rebuild one league (repeatable)

Leagues not named are copied from the current teams.h unchanged, so adding a
sport can never move or rename a football row (Home Assistant's team select
lists teams in this order). Leagues come from kLeagues in leagues.h. A league's
teams sit in an #if on its switch (league_switches.h), so the header holds the
leagues that are off too.

NFL and the other pro leagues come from the league team list. FBS membership is not exposed cleanly
by the teams endpoint (it returns FCS and D3 schools too), so the college
list is collected from a season's worth of FBS scoreboards and filtered by
conference id.

The college basketball team lists (men's and women's) are Division I only,
but they can trail a school that just finished moving up; see
college_basketball_teams(). Women's college volleyball's list is not Division
I's at all; see college_volleyball_teams(). Men's college hockey's list
holds Division II and III schools too; see college_hockey_teams(). College
lacrosse has no list there; see college_lacrosse_teams().
"""

import argparse
import datetime
import json
import re
import sys
import urllib.request
from pathlib import Path

SITE_ROOT = "https://site.api.espn.com/apis/site/v2/sports"
STANDINGS_ROOT = "https://site.api.espn.com/apis/v2/sports"
CORE_ROOT = "https://sports.core.api.espn.com/v2/sports"
D1_GROUP = "50"  # NCAA Division I, the parent of every D1 basketball conference
VOLLEYBALL_D1_GROUP = "90"  # the same in women's volleyball
HOCKEY_D1_GROUP = "51"  # the same in men's hockey ("NCAA Mens Hockey")
SITE = f"{SITE_ROOT}/football"

# ESPN conference group ids that make up the FBS.
FBS_GROUPS = {
    1: "ACC",
    4: "Big 12",
    5: "Big Ten",
    8: "SEC",
    9: "Pac-12",
    12: "Conference USA",
    15: "MAC",
    17: "Mountain West",
    18: "FBS Independents",
    37: "Sun Belt",
    151: "American",
}

COMPONENT = Path(__file__).resolve().parent.parent / "components" / "gameday"
OUT = COMPONENT / "teams.h"
sys.path.insert(0, str(COMPONENT))
from leagues_table import leagues  # noqa: E402

# Fewest teams a fresh list may have before the run is treated as a bad read.
MIN_TEAMS = {
    "NFL": 32,
    "NCAA": 120,
    "MLB": 30,
    "MLS": 29,
    "EPL": 20,
    "NWSL": 14,
    "NBA": 30,
    "WNBA": 13,
    "MCBB": 350,
    "WCBB": 350,
    "NHL": 32,
    "WCVB": 340,
    "MCHK": 60,
    "LALIGA": 20,
    "BUNDESLIGA": 18,
    "SERIEA": 20,
    "LIGUE1": 18,
    "LIGAMX": 18,
    "EFLC": 24,
    "WSL": 14,
    "PLL": 8,
    "NLL": 12,
    "MCLAX": 70,
    "WCLAX": 125,
}


# ESPN returns 403 to most unfamiliar agents but accepts ones that start with "curl/".
def get(url):
    req = urllib.request.Request(url, headers={"User-Agent": "curl/8.0 gameday-scoreboard"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.load(r)


def nfl_teams():
    data = get(f"{SITE}/nfl/teams?limit=100")
    teams = []
    for entry in data["sports"][0]["leagues"][0]["teams"]:
        t = entry["team"]
        teams.append(("NFL", int(t["id"]), t["abbreviation"], t["displayName"], 0))
    return teams


def ncaa_teams():
    found = {}
    for week in range(1, 16):
        url = f"{SITE}/college-football/scoreboard?groups=80&limit=400&week={week}"
        try:
            data = get(url)
        except Exception as ex:  # a missing week is not fatal
            print(f"week {week}: {ex}", file=sys.stderr)
            continue
        for ev in data.get("events", []):
            for comp in ev["competitions"][0]["competitors"]:
                t = comp["team"]
                conf = int(t.get("conferenceId", 0) or 0)
                if conf not in FBS_GROUPS:
                    continue
                found[int(t["id"])] = ("NCAA", int(t["id"]), t["abbreviation"], t["displayName"], conf)
    return list(found.values())


# Clubs ESPN still lists that have folded: the NLL's Ottawa Black Bears and
# Philadelphia Wings, in September 2026.
FOLDED = {130222, 125430}


def pro_teams(league, path):
    data = get(f"{SITE_ROOT}/{path}/teams?limit=1000")
    teams = []
    for entry in data["sports"][0]["leagues"][0]["teams"]:
        t = entry["team"]
        if int(t["id"]) not in FOLDED:
            teams.append((league, int(t["id"]), t["abbreviation"], t["displayName"], 0))
    return teams


def college_basketball_teams(league, path):
    """ESPN's college basketball lists (men's and women's) hold only
    Division I teams but can miss a school that just finished moving up.
    The D1 standings (one table per conference) name every member. A team
    in the standings but not in the list is kept only when its team
    endpoint places it under Division I, so a school that has since left
    D1 stays out."""
    found = {row[1]: row for row in pro_teams(league, path)}
    standings = get(f"{STANDINGS_ROOT}/{path}/standings?group={D1_GROUP}")
    for conf in standings.get("children", []):
        for entry in conf.get("standings", {}).get("entries", []):
            tid = int(entry["team"]["id"])
            if tid in found:
                continue
            t = get(f"{SITE_ROOT}/{path}/teams/{tid}")["team"]
            parent = ((t.get("groups") or {}).get("parent") or {}).get("id")
            if str(parent) == D1_GROUP:
                print(f"{league}: adding {t['displayName']} ({tid}), missing from the team list")
                found[tid] = (league, tid, t["abbreviation"], t["displayName"], 0)
    return list(found.values())


def college_volleyball_teams(league, path):
    """ESPN's volleyball team list is not Division I's: in November 2026 it
    had eleven schools from elsewhere and placeholder rows ("TBD"), and
    missed eight Division I teams. The D1 standings name the members, by
    conference with group=90 and in one table without it; each read had
    schools the other missed, so both count."""
    found = {}
    for query in (f"?group={VOLLEYBALL_D1_GROUP}", ""):
        standings = get(f"{STANDINGS_ROOT}/{path}/standings{query}")
        tables = standings.get("children", [])
        if not query:
            tables = [t for t in tables if str(t.get("id")) == VOLLEYBALL_D1_GROUP]
        for table in tables:
            for entry in table.get("standings", {}).get("entries", []):
                t = entry["team"]
                tid = int(t["id"])
                found[tid] = (league, tid, t["abbreviation"], volleyball_name(t), 0)
    return list(found.values())


def college_hockey_teams(league, path):
    """ESPN's men's hockey team list mixes Division I with Division II and
    III schools (116 teams in December 2026). The D1 standings, one table
    per conference under group 51, name the members (62 then), but some of
    their names are off ("Alaska Bulldogs" for the Nanooks, Union's old
    "Dutchmen"), so each member takes its name and abbreviation from the
    team list where it is there. A D1 school the standings miss stops the
    run (check_hockey_scoreboards)."""
    listed = {int(e["team"]["id"]): e["team"] for e in
              get(f"{SITE_ROOT}/{path}/teams?limit=1000")["sports"][0]["leagues"][0]["teams"]}
    standings = get(f"{STANDINGS_ROOT}/{path}/standings?group={HOCKEY_D1_GROUP}")
    found = {}
    for conf in standings.get("children", []):
        for entry in conf.get("standings", {}).get("entries", []):
            t = listed.get(int(entry["team"]["id"]), entry["team"])
            tid = int(t["id"])
            found[tid] = (league, tid, t["abbreviation"], " ".join(t["displayName"].split()), 0)
    check_hockey_scoreboards(path, found)
    return list(found.values())


def check_hockey_scoreboards(path, found):
    """A D1 school missing from the standings still plays D1 schools: every
    team that met two or more different D1 teams in the last four weeks'
    scoreboards has to be in found. An exhibition against a lower division
    school is one team met, so it doesn't count."""
    met = {}
    day = datetime.date.today()
    for _ in range(28):
        day -= datetime.timedelta(days=1)
        data = get(f"{SITE_ROOT}/{path}/scoreboard?limit=300&dates={day:%Y%m%d}")
        for ev in data.get("events", []):
            ids = [int(c["id"]) for c in ev["competitions"][0]["competitors"]]
            for a in ids:
                for b in ids:
                    if a != b and b in found:
                        met.setdefault(a, set()).add(b)
    missing = sorted(tid for tid, opps in met.items() if tid not in found and len(opps) >= 2)
    if missing:
        sys.exit(f"MCHK: teams {missing} played D1 teams but aren't in the D1 standings")
    if len(met) < len(found) // 2:
        sys.exit(f"MCHK: only {len(met)} teams in four weeks of scoreboards; is it the off season?")
    print(f"MCHK: {len(met)} teams in four weeks of scoreboards, every one that met two D1 teams is listed")


def pll_teams(league, path):
    """The PLL's list holds its clubs, and the national and All-Star teams
    of its summer events, which have no color."""
    listed = get(f"{SITE_ROOT}/{path}/teams?limit=1000")["sports"][0]["leagues"][0]["teams"]
    return [(league, int(t["id"]), t["abbreviation"], t["displayName"], 0)
            for t in (e["team"] for e in listed) if t.get("color")]


def college_lacrosse_teams(league, path):
    """ESPN's site list and standings are empty for college lacrosse. Its
    core API lists Division I and, in December 2026, two schools from
    elsewhere on the women's side that ESPN has no games for: a member met
    two or more others in the last spring's March and April. A school has
    one id across college sports; a name none of its other teams has ("Xavier
    Muskateers") gives way to basketball's."""
    sport, slug = path.split("/")
    core = f"{CORE_ROOT}/{sport}/leagues/{slug}/teams"
    ids = [int(i["$ref"].split("?")[0].rsplit("/", 1)[1]) for i in get(f"{core}?limit=1000")["items"]]
    today = datetime.date.today()
    year = today.year if today.month > 4 else today.year - 1
    met = {}
    for n in range(61):
        day = datetime.date(year, 3, 1) + datetime.timedelta(days=n)
        data = get(f"{SITE_ROOT}/{path}/scoreboard?limit=300&dates={day:%Y%m%d}")
        for ev in data.get("events", []):
            a, b = (int(c["id"]) for c in ev["competitions"][0]["competitors"])
            met.setdefault(a, set()).add(b)
            met.setdefault(b, set()).add(a)
    basketball, names = {}, set()
    for lg, tid, _a, name, _g in current_rows():
        if lg == ("MCBB" if league == "MCLAX" else "WCBB"):
            basketball[tid] = name
        if lg not in ("MCLAX", "WCLAX"):
            names.add((tid, name))
    found = []
    for tid in ids:
        t = get(f"{core}/{tid}")
        if len(met.get(tid, ())) < 2:
            print(f"{league}: leaving out {t['displayName']} ({tid}), no games in spring {year}")
            continue
        name = t["displayName"] if (tid, t["displayName"]) in names else basketball.get(tid, t["displayName"])
        found.append((league, tid, t["abbreviation"], name, 0))
    return found


def volleyball_name(t):
    """Volleyball's standings can leave a school without a mascot, filling
    the name with the school again ("Valparaiso VALPARAISO" in November
    2026). ESPN uses one team id across college sports, so take the men's
    basketball name for that id, or the school alone if there is none."""
    location, name = t.get("location", ""), t.get("name", "")
    if name and name.casefold() != location.casefold():
        return t["displayName"]
    basketball = {tid: n for lg, tid, _a, n, _g in current_rows() if lg == "MCBB"}
    fixed = basketball.get(int(t["id"])) or location or t["displayName"]
    print(f"WCVB: {t['displayName']} ({t['id']}) has no mascot, using {fixed}")
    return fixed


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def unescape(s):
    return re.sub(r"\\(.)", r"\1", s)


def league_table():
    """(enum name, ESPN path) in kLeagues order."""
    return [(row["league"], row["path"]) for row in leagues(off=True)]


def current_rows():
    if not OUT.exists():
        return []
    rows = re.findall(r'\{League::(\w+), (\d+), "((?:[^"\\]|\\.)*)", "((?:[^"\\]|\\.)*)", (\d+)\}',
                      OUT.read_text(encoding="utf-8"))
    return [(lg, int(tid), unescape(a), unescape(n), int(g)) for lg, tid, a, n, g in rows]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--league", action="append", default=[], help="league to rebuild, e.g. mlb (repeatable)")
    ap.add_argument("--rewrite", action="store_true", help="rebuild nothing, only re-emit the header")
    args = ap.parse_args()
    table = league_table()
    paths = dict(table)
    rebuild = [] if args.rewrite else [x.upper() for x in args.league] or ["NFL", "NCAA"]
    for lg in rebuild:
        if lg not in paths:
            sys.exit(f"{lg} is not in kLeagues (leagues.h)")

    by_league = {}
    for row in current_rows():
        by_league.setdefault(row[0], []).append(row)
    for lg in rebuild:
        if lg == "NFL":
            fresh = nfl_teams()
        elif lg == "NCAA":
            fresh = ncaa_teams()
        elif lg in ("MCBB", "WCBB"):
            fresh = college_basketball_teams(lg, paths[lg])
        elif lg == "WCVB":
            fresh = college_volleyball_teams(lg, paths[lg])
        elif lg == "MCHK":
            fresh = college_hockey_teams(lg, paths[lg])
        elif lg == "PLL":
            fresh = pll_teams(lg, paths[lg])
        elif lg in ("MCLAX", "WCLAX"):
            fresh = college_lacrosse_teams(lg, paths[lg])
        else:
            fresh = pro_teams(lg, paths[lg])
        print(f"{lg}: {len(fresh)} teams")
        if len(fresh) < MIN_TEAMS.get(lg, 1):
            sys.exit(f"expected at least {MIN_TEAMS[lg]} {lg} teams; is it the off season?")
        by_league[lg] = sorted(fresh, key=lambda r: r[3])

    lines = [
        "// Generated by scripts/build_teams.py. Do not edit by hand.",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        '#include "leagues.h"',
        "",
        "namespace espn {",
        "",
        "struct Team {",
        "  League league;",
        "  uint32_t espn_id;",
        "  const char *abbr;",
        "  const char *name;",
        "  uint32_t group;  // conference group id for the college scoreboard, 0 otherwise",
        "};",
        "",
        "inline constexpr Team kTeams[] = {",
    ]
    for lg, _path in table:
        if lg not in by_league:
            continue
        lines.append(f"#if LEAGUE_{lg}()")
        for league, tid, abbr, name, group in by_league[lg]:
            lines.append(f"    {{League::{league}, {tid}, {cstr(abbr)}, {cstr(name)}, {group}}},")
        lines.append("#endif")
    lines += [
        "};",
        "",
        "inline constexpr size_t kTeamCount = sizeof(kTeams) / sizeof(kTeams[0]);",
        "",
        "}  // namespace espn",
        "",
    ]
    OUT.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"wrote {OUT}")
    print("next: scripts/build_home_teams.py (--fetch when a college was added), then scripts/build_web.py")


if __name__ == "__main__":
    main()
