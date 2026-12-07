#!/usr/bin/env python3
"""Read a golf course from OpenStreetMap and write it to scripts/data/golf/.

    python3 scripts/osm_golf_course.py find "Pebble Beach" --near 36.57,-121.95
    python3 scripts/osm_golf_course.py fetch way/123456 /tmp/pebble.json
    python3 scripts/osm_golf_course.py reduce /tmp/pebble.json scripts/data/golf/pebble_beach_osm.json \\
        --name "Pebble Beach Golf Links" --espn-id 10
    python3 scripts/build_golf_holes.py
    python3 scripts/osm_golf_course.py --selftest

`find` lists the courses OpenStreetMap has under that name (leisure=golf_course
ways and relations) with how many golf=hole ways each holds. `fetch` reads
one course's holes, greens, tees, bunkers, fairways, water and streams through
the Overpass API, inside that course's outline, and saves the answer as it
came. `reduce` turns that answer into the course file the packer reads: the
18 holes (number, par, name and the center line from tee to green) and the
shapes, in 0..1 of the course's box with y pointing down, turned so the
course fills a wide panel best.

A course needs all 18 holes mapped as golf=hole ways with a ref of 1 to 18;
`reduce` refuses one with gaps or two holes with the same ref and names them.
Where a club has two courses inside one outline, pass `--course-name` to
keep the holes whose golf:course:name holds that text (the refusal lists the
names it saw), or `--skip-way` for single holes. A hole with no par in OpenStreetMap gets par 0: the
panel takes par from ESPN, never from here.

Fix a mistake in the map by editing OpenStreetMap itself, then fetch again. If
a course file ever needs a hand edit, make it in the JSON in this repository:
the JSON is the ODbL database we offer, so the edit has to live there.

Map data (c) OpenStreetMap contributors, under the Open Database License 1.0
(scripts/data/golf/README.md).
"""

import argparse
import datetime
import json
import math
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

OVERPASS = (os.environ["OVERPASS_URL"],) if os.environ.get("OVERPASS_URL") else (
    "https://overpass-api.de/api/interpreter",
    "https://overpass.private.coffee/api/interpreter",
)
AGENT = "gameday-scoreboard course script"

GOLF_KINDS = "hole|green|tee|bunker|fairway|water_hazard|lateral_water_hazard"
STREAMS = ("stream", "river", "ditch", "canal")
SHAPE_KINDS = ("fairway", "green", "bunker", "water", "tee", "stream")

# The course is turned to fill this box best (the panel's 128x56 below an
# 8 row header, less a pixel each side).
FIT_W, FIT_H = 126, 54
PAD = 0.0006  # degrees around the holes' box that shapes may reach into
MARGIN = 0.04  # of the box on each side, so outlines don't touch the edge


def overpass(query):
    """Ask each server in turn; a busy one (429, 502, 504) is common."""
    data = urllib.parse.urlencode({"data": query}).encode()
    why = []
    for attempt in range(3):
        if attempt:
            time.sleep(30 * attempt)
        got = _overpass_once(data, why)
        if got is not None:
            return got
    raise SystemExit("Overpass didn't answer: " + "; ".join(why))


def _overpass_once(data, why):
    for url in OVERPASS:
        req = urllib.request.Request(url, data=data, headers={"User-Agent": AGENT})
        try:
            with urllib.request.urlopen(req, timeout=180) as r:
                body = r.read()
        except (urllib.error.URLError, TimeoutError) as e:
            why.append(f"{url}: {getattr(e, 'code', '') or e}")
            continue
        try:
            return json.loads(body)
        except ValueError:
            # Overpass answers a timeout or overload as an HTML page with 200.
            why.append(f"{url}: not JSON: {body[:120]!r}")
    return None


def find(name, near=None):
    # A name search over the whole planet is slow and Overpass often turns it
    # down; `near` (lat,lon) keeps it to 8 km around that point.
    where = f"(around:8000,{near})" if near else ""
    q = f"""[out:json][timeout:90];
(way["leisure"="golf_course"]["name"~"{name}",i]{where};
 relation["leisure"="golf_course"]["name"~"{name}",i]{where};)->.c;
foreach.c->.one(
  .one out tags center;
  .one map_to_area->.a;
  way["golf"="hole"](area.a);
  out count;
);"""
    els = overpass(q)["elements"]
    rows = []
    for e in els:
        if e["type"] in ("way", "relation"):
            c = e.get("center", {})
            rows.append([f"{e['type']}/{e['id']}", e["tags"].get("name", ""), c.get("lat"), c.get("lon"), None])
        elif e["type"] == "count" and rows:
            rows[-1][4] = int(e["tags"].get("ways", e["tags"].get("total", 0)))
    for ref, nm, lat, lon, holes in rows:
        print(f"{ref:20} {holes if holes is not None else '?':>3} holes  {lat}, {lon}  {nm}")
    if not rows:
        print(f"no golf course named like {name!r}")
    return 0


def fetch(ref, dst):
    kind, _, num = ref.partition("/")
    if kind not in ("way", "relation") or not num.isdigit():
        raise SystemExit("give the course as way/<id> or relation/<id> (from find)")
    q = f"""[out:json][timeout:180];
{kind}({num});
map_to_area->.a;
(
  way["golf"~"^({GOLF_KINDS})$"](area.a);
  relation["golf"~"^({GOLF_KINDS})$"](area.a);
  way["natural"="water"](area.a);
  relation["natural"="water"](area.a);
  way["waterway"~"^({'|'.join(STREAMS)})$"](area.a);
);
out geom;"""
    doc = overpass(q)
    with open(dst, "w", encoding="utf-8") as f:
        json.dump(doc, f)
    holes = sum(1 for e in doc["elements"] if e.get("tags", {}).get("golf") == "hole")
    print(f"{len(doc['elements'])} elements, {holes} golf=hole ways, saved to {dst}")
    return 0


def shape_kind(tags):
    if tags.get("waterway") in STREAMS:
        return "stream"
    golf = tags.get("golf")
    if tags.get("natural") == "water" or golf in ("water_hazard", "lateral_water_hazard"):
        return "water"
    return golf if golf in SHAPE_KINDS else None


def reduce(els, name, espn_id=0, skip=(), source_date=None, course_name=None):
    """The course file's dict from Overpass elements."""
    holes = {}
    dupes = {}
    seen_courses = set()
    for e in els:
        t = e.get("tags", {})
        if e["type"] != "way" or t.get("golf") != "hole" or e["id"] in skip:
            continue
        cn = t.get("golf:course:name", "")
        if cn:
            seen_courses.add(cn)
        if course_name and course_name.lower() not in cn.lower():
            continue
        ref = t.get("ref", "").strip()
        if not ref.isdigit() or not 1 <= int(ref) <= 18 or "geometry" not in e:
            continue
        n = int(ref)
        par = t.get("par", "").strip()
        hole = {"id": e["id"], "par": int(par) if par.isdigit() else 0, "name": t.get("name", ""),
                "line": [(p["lon"], p["lat"]) for p in e["geometry"]]}
        if n in holes:
            dupes.setdefault(n, [holes[n]["id"]]).append(e["id"])
        holes[n] = hole
    problems = []
    if dupes:
        problems.append("holes mapped twice (pass --skip-way for the other course's): " +
                        ", ".join(f"{n}: ways {' '.join(map(str, ids))}" for n, ids in sorted(dupes.items())))
        if seen_courses:
            problems.append("golf:course:name on its holes: " + ", ".join(sorted(seen_courses)) +
                            " (pass --course-name)")
    gaps = [n for n in range(1, 19) if n not in holes]
    if gaps:
        problems.append("holes not mapped: " + " ".join(map(str, gaps)))
    if problems:
        raise ValueError("; ".join(problems))

    pts = [p for h in holes.values() for p in h["line"]]
    lon0 = sum(p[0] for p in pts) / len(pts)
    lat0 = sum(p[1] for p in pts) / len(pts)
    k = math.cos(math.radians(lat0))

    def xy(p):
        return ((p[0] - lon0) * k, -(p[1] - lat0))

    xs = [xy(p)[0] for p in pts]
    ys = [xy(p)[1] for p in pts]
    box = (min(xs) - PAD, min(ys) - PAD, max(xs) + PAD, max(ys) + PAD)

    def inside(ring):
        return any(box[0] <= x <= box[2] and box[1] <= y <= box[3] for x, y in ring)

    shapes = {kind: [] for kind in SHAPE_KINDS}
    for e in els:
        kind = shape_kind(e.get("tags", {}))
        if kind is None:
            continue
        rings = []
        if e["type"] == "way" and "geometry" in e:
            rings.append([xy((p["lon"], p["lat"])) for p in e["geometry"]])
        elif e["type"] == "relation":
            for m in e.get("members", []):
                if m.get("role") in ("outer", "") and "geometry" in m:
                    rings.append([xy((p["lon"], p["lat"])) for p in m["geometry"]])
        for r in rings:
            if len(r) >= (2 if kind == "stream" else 3) and inside(r):
                shapes[kind].append(r)

    all_pts = [xy(p) for p in pts]
    best = None
    for deg in range(0, 180, 3):
        a = math.radians(deg)
        rot = [(x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)) for x, y in all_pts]
        w = max(p[0] for p in rot) - min(p[0] for p in rot)
        h = max(p[1] for p in rot) - min(p[1] for p in rot)
        s = min(FIT_W / w, FIT_H / h)
        if best is None or s > best[0]:
            best = (s, a)
    a = best[1]

    def rot(p):
        x, y = p
        return (x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a))

    rp = [rot(p) for p in all_pts]
    minx, miny = min(p[0] for p in rp), min(p[1] for p in rp)
    maxx, maxy = max(p[0] for p in rp), max(p[1] for p in rp)
    W, H = maxx - minx, maxy - miny

    def norm(p):
        x, y = rot(p)
        return (round(MARGIN + (1 - 2 * MARGIN) * (x - minx) / W, 4),
                round(MARGIN + (1 - 2 * MARGIN) * (y - miny) / H, 4))

    date = source_date or datetime.date.today().isoformat()
    return {"name": name, "espn_course_id": int(espn_id),
            "source": f"OpenStreetMap, Overpass, {date}",
            "credit": "Map data (c) OpenStreetMap contributors, ODbL 1.0",
            "aspect": round(W / H, 3),
            "holes": [{"n": n, "par": holes[n]["par"], "name": holes[n]["name"],
                       "line": [norm(xy(p)) for p in holes[n]["line"]]} for n in sorted(holes)],
            "shapes": {kind: [[norm(p) for p in r] for r in v] for kind, v in shapes.items()}}


def reduce_files(srcs, dst, name, espn_id, skip, course_name):
    els = []
    for src in srcs:
        with open(src, encoding="utf-8") as f:
            els += json.load(f)["elements"]
    try:
        out = reduce(els, name, espn_id, set(skip), course_name=course_name)
    except ValueError as e:
        print(f"{name}: {e}", file=sys.stderr)
        return 1
    with open(dst, "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False)
    print(f"{name}: {len(out['holes'])} holes, aspect {out['aspect']},",
          {kind: len(v) for kind, v in out["shapes"].items()})
    return 0


def selftest():
    """A made-up 18 hole course in a row, with a green and tee on each."""
    els = []
    nid = 1
    for n in range(1, 19):
        lon = -80.0 + n * 0.002
        line = [{"lat": 33.0, "lon": lon}, {"lat": 33.003, "lon": lon}]
        els.append({"type": "way", "id": nid, "tags": {"golf": "hole", "ref": str(n), "par": "4"},
                    "geometry": line})
        nid += 1
        for kind, lat in (("green", 33.003), ("tee", 33.0)):
            ring = [{"lat": lat + dy, "lon": lon + dx} for dx, dy in
                    ((-1e-4, -1e-4), (1e-4, -1e-4), (1e-4, 1e-4), (-1e-4, 1e-4), (-1e-4, -1e-4))]
            els.append({"type": "way", "id": nid, "tags": {"golf": kind}, "geometry": ring})
            nid += 1
    els.append({"type": "way", "id": nid, "tags": {"waterway": "stream"},
                "geometry": [{"lat": 33.0015, "lon": -80.0}, {"lat": 33.0015, "lon": -79.98},
                             {"lat": 33.0015, "lon": -79.96}]})
    nid += 1
    els.append({"type": "way", "id": nid, "tags": {"natural": "water"},  # far away: dropped
                "geometry": [{"lat": 34.0, "lon": -81.0}, {"lat": 34.001, "lon": -81.0},
                             {"lat": 34.001, "lon": -81.001}]})
    fails = 0

    def check(ok, what):
        nonlocal fails
        if not ok:
            fails += 1
            print("FAIL:", what)

    out = reduce(els, "Test Links", 42, source_date="2026-12-03")
    check([h["n"] for h in out["holes"]] == list(range(1, 19)), "18 holes in order")
    check(all(h["par"] == 4 and h["name"] == "" for h in out["holes"]), "par kept, no name is empty")
    check(out["espn_course_id"] == 42 and out["source"].endswith("2026-12-03"), "id and date")
    check(len(out["shapes"]["green"]) == 18 and len(out["shapes"]["tee"]) == 18, "greens and tees")
    check(len(out["shapes"]["stream"]) == 1 and not out["shapes"]["water"], "stream kept, far water dropped")
    every = [p for h in out["holes"] for p in h["line"]]
    every += [p for v in out["shapes"].values() for r in v for p in r]
    check(all(-0.05 <= x <= 1.05 and -0.05 <= y <= 1.05 for x, y in every), "points in the box")
    # A row of holes is wide: the turn should lay it along x.
    check(out["aspect"] > 2, f"aspect {out['aspect']} should be wide")

    short = [e for e in els if e.get("tags", {}).get("ref") != "7"]
    try:
        reduce(short, "Gap", 0)
        check(False, "a missing hole is refused")
    except ValueError as e:
        check("holes not mapped: 7" in str(e), f"names the gap: {e}")
    twice = els + [dict(els[0], id=9999)]
    try:
        reduce(twice, "Twice", 0)
        check(False, "a hole mapped twice is refused")
    except ValueError as e:
        check("1: ways 1 9999" in str(e), f"names both ways: {e}")
    check(len(reduce(twice, "Twice", 0, skip={9999})["holes"]) == 18, "--skip-way drops the other way")
    par3 = dict(els[0], id=9998, tags={"golf": "hole", "ref": "1", "par": "3", "golf:course:name": "Par 3 Course"})
    main_course = [dict(e, tags=dict(e["tags"], **{"golf:course:name": "Test Links"}))
                   if e.get("tags", {}).get("golf") == "hole" else e for e in els]
    try:
        reduce(main_course + [par3], "Two", 0)
        check(False, "two courses' holes are refused")
    except ValueError as e:
        check("Par 3 Course, Test Links" in str(e), f"lists the course names: {e}")
    two = reduce(main_course + [par3], "Two", 0, course_name="test links")
    check(two["holes"][0]["par"] == 4, "--course-name keeps the main course's 1st")
    print("osm_golf_course selftest:", "ok" if not fails else f"{fails} failed")
    return 1 if fails else 0


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--selftest":
        return selftest()
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    f = sub.add_parser("find", help="list courses by name")
    f.add_argument("name")
    f.add_argument("--near", help="lat,lon: only courses within 8 km of it")
    g = sub.add_parser("fetch", help="read one course through Overpass")
    g.add_argument("course", help="way/<id> or relation/<id>")
    g.add_argument("out")
    r = sub.add_parser("reduce", help="write the course file")
    r.add_argument("src", nargs="+", help="saved Overpass answers")
    r.add_argument("out")
    r.add_argument("--name", required=True)
    r.add_argument("--espn-id", type=int, default=0, help="ESPN's course id (the leaderboard's courses list)")
    r.add_argument("--skip-way", type=int, action="append", default=[], help="a golf=hole way to leave out")
    r.add_argument("--course-name", help="keep holes whose golf:course:name holds this text")
    args = ap.parse_args()
    if args.cmd == "find":
        return find(args.name, args.near)
    if args.cmd == "fetch":
        return fetch(args.course, args.out)
    return reduce_files(args.src, args.out, args.name, args.espn_id, args.skip_way, args.course_name)


if __name__ == "__main__":
    sys.exit(main())
