#!/usr/bin/env python3
"""Make the map of one area for the panel (components/gameday/area_map.h).

    python3 scripts/build_area_map.py 32.78,-96.80 out/        # the area a town is in
    python3 scripts/build_area_map.py 32.78,-96.80 out/ --cache tmp/ --picture
    python3 scripts/build_area_map.py 64.14,-21.94 out/ --extract iceland-latest.osm.pbf
    python3 scripts/build_area_map.py --selftest

Reads roads, water, rivers and traffic signals from OpenStreetMap through the
Overpass API, one area at a time, and runways from OurAirports' runways.csv
(public domain). `--cache` keeps the answers, so a second run asks nobody.
`--picture` saves a PNG beside the file, to look at it. Needs shapely, and
Pillow for the picture.

Overpass is for one town or a few: its servers are shared and free. `--extract`
reads a country or state file from download.geofabrik.de instead, and asks no
server for map data. An area over the file's border comes out cut off there.
It needs pyosmium (`pip install osmium`). build_area_maps.py makes every area
of whole countries that way.

Map data (c) OpenStreetMap contributors. A file this makes is a database made
from it, so it is under the Open Database License 1.0 (NOTICE.md).
"""

import argparse
import csv
import datetime
import json
import math
import os
import struct
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import zlib

import numpy as np
from shapely import STRtree, contains_xy, from_wkb, get_coordinates, prepare
from shapely.geometry import LineString, MultiPoint, Point, Polygon, box
from shapely.ops import linemerge, nearest_points, polygonize, unary_union

OVERPASS = (os.environ["OVERPASS_URL"],) if os.environ.get("OVERPASS_URL") else (
    "https://overpass-api.de/api/interpreter",
    "https://overpass.private.coffee/api/interpreter",
)
RUNWAYS = "https://davidmegginson.github.io/ourairports-data/runways.csv"
AGENT = "gameday-scoreboard map script"

VERSION = 1
UNIT_KM = 0.01
KM_DEG = 111.195
REACH_KM = 60.0
MAX_BYTES = 48 * 1024  # kAreaMaxBytes
ROAD_BYTES = 14 * 1024  # smaller roads are left out past this
WATER_BYTES = 10 * 1024  # and smaller lakes past this
RIVER_BYTES = 4 * 1024
LIGHTS = 500
ROUND = 4  # a rounded corner's steps: 80 m around a road comes out under 2 m off

ROAD, WATER, RUNWAY, LIGHT, RIVER = 1, 2, 3, 4, 5  # AreaKind
POINTS, LINE, AREA = 0, 1, 2  # AreaForm
ROADS = ("motorway", "trunk", "primary", "secondary")  # rank 1 to 4


def half(v):
    """Half degrees, halves rounded away from zero as lroundf does."""
    return int(math.copysign(math.floor(abs(v) * 2 + 0.5), v))


def area_of(lat, lon):
    a, o = half(lat), half(lon)
    return a, -360 if o == 360 else o


def area_name(area):
    a, o = area
    return "%s%03d%s%04d.gdam" % ("s" if a < 0 else "n", abs(a) * 5, "w" if o < 0 else "e", abs(o) * 5)


class Flat:
    """Kilometers east and north of the center, as AreaMap::east and north."""

    def __init__(self, lat, lon):
        self.lat, self.lon, self.kx = lat, lon, KM_DEG * math.cos(math.radians(lat))

    def __call__(self, lat, lon):
        return ((lon - self.lon + 540) % 360 - 180) * self.kx, (lat - self.lat) * KM_DEG

    def many(self, points):
        """The same for an array of latitudes and longitudes."""
        out = np.empty((len(points), 2))
        out[:, 0] = ((points[:, 1] - self.lon + 540) % 360 - 180) * self.kx
        out[:, 1] = (points[:, 0] - self.lat) * KM_DEG
        return out

    def boxes(self):
        """The area in degrees, south, west, north, east; two across the 180th meridian."""
        dn, de = REACH_KM / KM_DEG, min(REACH_KM / self.kx, 179.9)
        s, n, w, e = max(self.lat - dn, -90), min(self.lat + dn, 90), self.lon - de, self.lon + de
        if w < -180:
            return [(s, w + 360, n, 180), (s, -180, n, e)]
        if e > 180:
            return [(s, w, n, 180), (s, -180, n, e - 360)]
        return [(s, w, n, e)]


def fetch(urls, data=None, tries=4):
    """The first answer, going round the addresses."""
    for attempt in range(tries):
        url = urls[attempt % len(urls)]
        try:
            req = urllib.request.Request(url, data=data, headers={"User-Agent": AGENT})
            with urllib.request.urlopen(req, timeout=300) as r:
                return r.read()
        except (urllib.error.URLError, TimeoutError, ConnectionError) as e:
            why = str(e)
        print("no answer from %s: %s" % (url, why), file=sys.stderr)
        time.sleep(15 * (attempt + 1))
    raise SystemExit("gave up: " + why)


def overpass(body, boxes, cache, name):
    path = cache and os.path.join(cache, name + ".json")
    if path and os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    query = "[out:json][timeout:240];(" + "".join(body % {"box": "(%.5f,%.5f,%.5f,%.5f)" % b} for b in boxes) + ");out geom;"
    data = urllib.parse.urlencode({"data": query}).encode()
    why = ""
    for attempt in range(4):
        got = json.loads(fetch(OVERPASS[attempt % len(OVERPASS):] + OVERPASS[:attempt % len(OVERPASS)], data))
        why = got.get("remark", "")
        if "error" not in why:  # a query that ran out of time or memory answers 200 with part of the map
            break
        time.sleep(30)
    else:
        raise SystemExit("Overpass: " + why)
    got = got["elements"]
    if path:
        with open(path, "w", encoding="utf-8") as f:
            json.dump(got, f)
    return got


def extract(path, boxes):
    """What build() asks Overpass for, from an .osm.pbf file, in the same shape
    but for "geometry", an array of latitudes and longitudes: a Python object
    for every point of a Great Lake took most of the time."""
    import osmium

    got = {"roads": [], "water": [], "coast": [], "rivers": [], "signals": []}
    # The lakes made of several ways come first, to know which ways to keep
    relations = []
    for o in osmium.FileProcessor(path, osmium.osm.RELATION).with_filter(osmium.filter.TagFilter(("natural", "water"))):
        relations.append([(m.ref, m.role) for m in o.members if m.type == "w"])
    parts = {ref: None for r in relations for ref, _ in r}

    wkb = osmium.geom.WKBFactory()

    def near(points):
        (s0, w0), (n0, e0) = points.min(axis=0), points.max(axis=0)
        return any(n0 >= s and s0 <= n and e0 >= w and w0 <= e for s, w, n, e in boxes)

    def points_of(o):
        try:
            points = get_coordinates(from_wkb(bytes.fromhex(wkb.create_linestring(o))))[:, ::-1]
        except (RuntimeError, osmium.InvalidLocationError):  # a point the file leaves out
            points = np.array([(n.lat, n.lon) for n in o.nodes if n.location.valid()]).reshape(-1, 2)
        return points if len(points) > 1 else None

    def shore(points):
        """A piece of a lake's shore. Away from the area it only has to close
        the ring, so most points go, and an island there goes whole."""
        if points is None or near(points):
            return points
        return None if (points[0] == points[-1]).all() else np.vstack((points[:-1:25], points[-1:]))

    # The filters run in C++; a loop in Python over every node takes minutes
    both = osmium.osm.NODE | osmium.osm.WAY
    for o in osmium.FileProcessor(path, both).with_locations().with_filter(osmium.filter.EntityFilter(osmium.osm.WAY)
                                                                        ).with_filter(osmium.filter.IdFilter(parts)):
        parts[o.id] = shore(points_of(o))
    wanted = osmium.filter.TagFilter(("highway", "traffic_signals"), ("natural", "water"), ("natural", "coastline"),
                                     ("waterway", "river"), *(("highway", v) for v in ROADS))
    for o in osmium.FileProcessor(path, both).with_locations().with_filter(wanted):
        if o.is_node():
            if o.tags.get("highway") == "traffic_signals":
                p = {"lat": o.location.lat, "lon": o.location.lon}
                if near(np.array([(p["lat"], p["lon"])])):
                    got["signals"].append(dict(p, type="node", tags={"highway": "traffic_signals"}))
            continue
        tags = o.tags
        what = ("roads" if tags.get("highway") in ROADS else "water" if tags.get("natural") == "water" else
                "coast" if tags.get("natural") == "coastline" else "rivers" if tags.get("waterway") == "river" else None)
        points = points_of(o) if what else None
        if points is not None and near(points):
            got[what].append({"type": "way", "id": o.id, "tags": {"highway": tags.get("highway")}, "geometry": points})
    for r in relations:
        members = [{"type": "way", "ref": ref, "role": role, "geometry": parts[ref]} for ref, role in r
                   if parts[ref] is not None]
        # A lake reaching past the area needs all its shore, or its ring never closes
        if any(near(m["geometry"]) for m in members):
            got["water"].append({"type": "relation", "tags": {"natural": "water"}, "members": members})
    return got


def lines_of(geom):
    if geom.is_empty:
        return []
    if geom.geom_type == "LineString":
        return [geom]
    return [g for part in getattr(geom, "geoms", []) for g in lines_of(part)]


def polys_of(geom):
    if geom.is_empty:
        return []
    if geom.geom_type == "Polygon":
        return [geom]
    return [g for part in getattr(geom, "geoms", []) for g in polys_of(part)]


def km(flat, e):
    """An element's points in kilometers, none when it has none."""
    g = e.get("geometry")
    if g is None:
        return np.empty((0, 2))
    if isinstance(g, list):  # Overpass, with nothing for a point it left out
        g = np.array([(p["lat"], p["lon"]) for p in g if p]).reshape(-1, 2)
    return flat.many(g)


def way(flat, e):
    pts = km(flat, e)
    return LineString(pts) if len(pts) > 1 else None


def inside(geom, frame):
    """The part in the frame. Most ways are all in it, and need no cutting."""
    w, s, e, n = geom.bounds
    fw, fs, fe, fn = frame.bounds
    return geom if w >= fw and s >= fs and e <= fe and n <= fn else geom.intersection(frame)


def merged(lines):
    return lines_of(linemerge(lines)) if len(lines) > 1 else list(lines)


class Near:
    """Finds the kept roads close to a line, in short pieces, so a check
    against a motorway doesn't walk all of it."""

    def __init__(self):
        self.cells = {}

    @staticmethod
    def pieces(line):
        pts = list(line.coords)
        return [LineString(pts[i:i + 9]) for i in range(0, len(pts) - 1, 8)]

    @staticmethod
    def around(bounds, by=0.0):
        w, s, e, n = bounds
        return [(x, y) for x in range(math.floor(w - by), math.floor(e + by) + 1)
                for y in range(math.floor(s - by), math.floor(n + by) + 1)]

    def add(self, line):
        for p in self.pieces(line):
            for c in self.around(p.bounds):
                self.cells.setdefault(c, []).append(p)

    def beside(self, line, near):
        got = {}
        for p in self.pieces(line):
            for c in self.around(p.bounds, near):
                for k in self.cells.get(c, ()):
                    if id(k) not in got and k.distance(p) < near:
                        got[id(k)] = k
        return list(got.values())


def thin(lines, kept, near):
    """The lines that aren't beside one already kept (a Near, which gets them
    added): a divided road is two lines in OpenStreetMap, one each way, and
    one is enough here."""
    out = []
    for line in sorted(lines, key=lambda g: -g.length):
        beside, new = kept.beside(line, near), []
        if not beside:
            new = [line]
        else:
            for part in lines_of(line.difference(unary_union([k.buffer(near, ROUND) for k in beside]))):
                if part.length < 4 * near:
                    continue
                # A cut end goes back to the road it was cut from, so no gap shows
                pts = list(part.coords)
                for at in (0, -1):
                    p = Point(pts[at])
                    road = min(beside, key=p.distance)
                    if p.distance(road) < near * 1.05:
                        pts.insert(0 if at == 0 else len(pts), nearest_points(road, p)[0].coords[0])
                new.append(LineString(pts))
        for g in new:
            kept.add(g)
        out += new
    return out


def units(pts):
    out = []
    for x, y in pts:
        p = (round(x / UNIT_KM), round(y / UNIT_KM))
        if not out or p != out[-1]:
            out.append(p)
    return out


def size(shapes):
    return sum(4 + 4 * len(p) for _, p in shapes)


def fit(shapes, limit):
    """As many as fit, in order; one too long to fit lets a shorter one in."""
    out, room = [], limit
    for s in shapes:
        if size([s]) <= room:
            out.append(s)
            room -= size([s])
    return out


def roads(elements, flat, frame):
    by = {r: [] for r in ROADS}
    for e in elements:
        rank = e.get("tags", {}).get("highway")
        g = way(flat, e) if rank in by else None
        if g:
            by[rank] += lines_of(inside(g, frame))
    kept, shapes, room = Near(), [], ROAD_BYTES
    for rank, name in enumerate(ROADS, 1):
        if rank == 4 and room < ROAD_BYTES // 2:
            break  # a city's streets would only show as a random few
        new = [g for g in merged([m.simplify(0.02) for m in merged(by[name])]) if g.length > 0.5]
        new = thin(new, kept, 0.08)
        new = sorted((g.simplify(0.05) for g in new), key=lambda g: -g.length)
        got = fit([(rank, p) for p in (units(g.coords) for g in new) if len(p) > 1], room)
        shapes += got
        room -= size(got)
    return shapes


def valid(poly):
    return poly if poly.is_valid else poly.buffer(0)


def shoelace(pts):
    """A ring's area. The north has thousands of ponds in one map, and this
    drops them before shapely has to look."""
    x, y = pts[:, 0], pts[:, 1]
    return abs(float((x[:-1] * y[1:] - x[1:] * y[:-1]).sum())) / 2


def rings(elements, flat, frame):
    """Each lake's polygon, from closed ways and multipolygon relations."""
    out = []
    for e in elements:
        if e["type"] == "way":
            pts = km(flat, e)
            if len(pts) > 3 and (pts[0] == pts[-1]).all() and shoelace(pts) > 0.03:
                out.append(valid(Polygon(pts)))
        elif e["type"] == "relation":
            part = {"outer": [], "inner": []}
            for m in e.get("members", []):
                g = way(flat, m)
                if g:
                    part["inner" if m.get("role") == "inner" else "outer"].append(g)
            shape = unary_union(list(polygonize(unary_union(part["outer"])))) if part["outer"] else Polygon()
            if part["inner"]:
                shape = shape.difference(unary_union(list(polygonize(unary_union(part["inner"])))))
            out.append(shape)
    # Ponds go now, and detail finer than two units: a big area has a million points
    wide = frame.buffer(1, join_style="mitre")
    return [inside(g, wide).simplify(2 * UNIT_KM) for g in out if g.area > 0.04]


def sea(coast, frame):
    """The faces of the frame that the coastline has on its right, where
    OpenStreetMap keeps the water. None without a coast in the frame."""
    cut = [g for c in merged(coast) for g in lines_of(c.simplify(UNIT_KM).intersection(frame))]
    if not cut:
        return []
    faces = list(polygonize(unary_union(cut + [frame.boundary])))
    # A meter to each side of every piece of coast, weighed by the piece's length
    ends = [np.asarray(g.coords) for g in cut]
    p, q = np.vstack([e[:-1] for e in ends]), np.vstack([e[1:] for e in ends])
    d = np.hypot(*(q - p).T)
    p, q, d = p[d >= 0.002], q[d >= 0.002], d[d >= 0.002]
    mid, off = (p + q) / 2, np.column_stack((q[:, 1] - p[:, 1], p[:, 0] - q[:, 0])) / d[:, None] * 0.001
    votes = []
    for f in faces:
        prepare(f)
        w, s, e, n = f.bounds
        near = ((mid > (w - 0.01, s - 0.01)) & (mid < (e + 0.01, n + 0.01))).all(axis=1)
        m, o, long = mid[near], off[near], d[near]
        votes.append(sum(sign * long[contains_xy(f, *(m + sign * o).T)].sum() for sign in (1, -1)))
    return [f for f, v in zip(faces, votes) if v > 0]


def whole(poly):
    """The polygon cut into ones without holes."""
    if not poly.interiors:
        return [poly]
    x = Polygon(poly.interiors[0]).representative_point().x
    w, s, e, n = poly.bounds
    return [q for side in (box(w - 1, s - 1, x, n + 1), box(x, s - 1, e + 1, n + 1))
            for p in polys_of(poly.intersection(side)) for q in whole(p)]


def joined(shapes):
    """The polygons with the ones that touch made one, the rest left as they are."""
    polys = [p for g in shapes for p in polys_of(g)]
    group = list(range(len(polys)))

    def top(i):
        while group[i] != i:
            group[i] = i = group[group[i]]
        return i

    for a, b in STRtree(polys).query(polys, "intersects").T.tolist():
        group[top(a)] = top(b)
    sets = {}
    for i, p in enumerate(polys):
        sets.setdefault(top(i), []).append(p)
    return [p for v in sets.values() for p in (v if len(v) == 1 else polys_of(unary_union(v)))]


def water(lakes, coast, frame):
    everything = joined([valid(inside(g, frame)) for g in lakes] + sea(coast, frame))
    # Water under 120 m across goes: a narrow river's winding banks would take
    # the room of every lake, and rivers() draws it as a line. Lake by lake,
    # because shapely's time for thousands at once goes by their number squared
    everything = [p for g in everything for p in polys_of(g.buffer(-0.06, ROUND).buffer(0.06, ROUND))]
    steps = ((0.05, 0.10), (0.08, 0.25), (0.12, 0.6), (0.2, 1.5), (0.3, 3), (0.45, 5), (0.7, 8), (1, 12))
    for tol, least in steps:
        shapes, room, lost = [], WATER_BYTES, 0
        # The north has thousands of lakes in one map. The ones too small for this
        # step go before the slow smoothing, and a step far over the room is skipped
        everything = [p.simplify(tol / 5) for p in everything if p.area > least / 2]
        rough = len(get_coordinates([p.simplify(tol) for p in everything]))
        if tol < 0.2 and 4 * rough > 3 * WATER_BYTES:
            continue
        # Islands and gaps too small to see go with the detail
        smooth = [q for g in joined([p.buffer(tol / 2, ROUND) for p in everything])
                  for q in polys_of(g.buffer(-tol / 2, ROUND).simplify(tol))]
        for p in sorted(smooth, key=lambda g: -g.area):
            if p.area < least:
                continue
            p = Polygon(p.exterior, [r for r in p.interiors if Polygon(r).area >= least])
            parts = [(0, pts) for pts in (units(list(q.exterior.coords)[:-1]) for q in whole(p)) if len(pts) > 2]
            # All of a lake or none of it: a sea with a piece missing ends at a straight line
            if size(parts) <= room:
                shapes += parts
                room -= size(parts)
            else:
                lost = max(lost, p.area)
        # Small lakes can be left out from here on, but nothing you'd miss
        if not lost or tol >= 0.2 and lost < 10:
            break
    return shapes


def rivers(elements, flat, frame, wet):
    lines = [g for w in (way(flat, e) for e in elements) if w for g in lines_of(inside(w, frame))]
    lines = [g for m in merged(lines) for g in lines_of(m.difference(wet)) if g.length > 3]
    shapes = [(0, units(g.simplify(0.08).coords)) for g in sorted(lines, key=lambda g: -g.length)]
    return fit([s for s in shapes if len(s[1]) > 1], RIVER_BYTES)


def runways(ends_of, flat):
    out = []
    for le, he in ends_of:
        if abs(le[0] - flat.lat) > 1:
            continue
        ends = [flat(*le), flat(*he)]
        long = math.dist(*ends)
        if not 0.6 <= long <= 6 or max(abs(v) for p in ends for v in p) > REACH_KM:
            continue
        out.append((long, (1 if long >= 2.4 else 2, units(ends))))
    return [s for _, s in sorted(out, key=lambda v: -v[0])][:120]


def lights(elements, flat):
    """Where the traffic signals are, at most LIGHTS of them: the busiest
    squares, each at the middle of its signals, ranked by how many."""
    pts = [flat(e["lat"], e["lon"]) for e in elements if e["type"] == "node"]
    pts = [p for p in pts if max(map(abs, p)) <= REACH_KM]
    side = 0.4
    while True:
        cells = {}
        for x, y in pts:
            cells.setdefault((math.floor(x / side), math.floor(y / side)), []).append((x, y))
        if len(cells) <= LIGHTS:
            break
        side *= 1.15
    by = {1: [], 2: [], 3: []}
    counts = sorted(map(len, cells.values()))
    for c in cells.values():
        below = sum(n < len(c) for n in counts) / len(counts)
        m = MultiPoint(c).centroid
        by[3 if below >= 0.8 else 2 if below >= 0.45 else 1].append((m.x, m.y))
    return [(rank, units(sorted(p))) for rank, p in sorted(by.items(), reverse=True) if p]


def pack(flat, layers, day):
    body = b""
    for kind, form, shapes in layers:
        data = b"".join(struct.pack("<HBB", len(p), rank, 0) + b"".join(struct.pack("<hh", *q) for q in p)
                        for rank, p in shapes)
        body += struct.pack("<BBHI", kind, form, len(shapes), len(data)) + data
    reach = round(REACH_KM / UNIT_KM)
    head = struct.pack("<4sBBHiiHHIII", b"GDAM", VERSION, len(layers), round(UNIT_KM * 10000),
                       round(flat.lat * 1e5), round(flat.lon * 1e5), reach, reach, 32 + len(body),
                       zlib.crc32(body), day)
    out = head + body
    if len(out) > MAX_BYTES:
        raise SystemExit("%d bytes, more than the panel takes" % len(out))
    return out


def picture(layers, path, px=960):
    from PIL import Image, ImageDraw
    im = Image.new("RGB", (px, px), (6, 8, 12))
    d = ImageDraw.Draw(im)
    k = px / (2 * REACH_KM) * UNIT_KM
    tone = {ROAD: [(230, 150, 50), (190, 115, 35), (120, 75, 25), (80, 52, 20)], WATER: [(16, 60, 120)],
            RIVER: [(16, 60, 120)], RUNWAY: [(255, 255, 255)] * 3, LIGHT: [(110, 100, 60), (190, 170, 100), (255, 235, 160)]}
    for kind, form, shapes in sorted(layers, key=lambda v: (WATER, RIVER, ROAD, RUNWAY, LIGHT).index(v[0])):
        for rank, pts in shapes:
            xy = [(px / 2 + x * k, px / 2 - y * k) for x, y in pts]
            c = tone[kind][max(rank - 1, 0)]
            if form == AREA:
                d.polygon(xy, fill=c)
            elif form == LINE:
                d.line(xy, fill=c, width=3 if kind == RUNWAY or (kind == ROAD and rank == 1) else 2)
            else:
                d.point(xy, fill=c)
    im.save(path)


def runway_list(cache):
    """Both ends of every open, paved runway in the world."""
    out = []
    for r in csv.DictReader(runway_text(cache).splitlines()):
        if r["closed"] == "1" or not r["surface"].upper().startswith(("ASP", "CON", "PEM", "BIT", "PAV")):
            continue  # grass and water strips have no lights to draw
        try:
            out.append([(float(r[a + "_latitude_deg"]), float(r[a + "_longitude_deg"])) for a in ("le", "he")])
        except ValueError:
            pass  # no position for an end
    return out


def runway_text(cache):
    path = cache and os.path.join(cache, "runways.csv")
    if path and os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            return f.read()
    text = fetch((RUNWAYS,)).decode("utf-8")
    if path:
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write(text)
    return text


def layers_of(flat, have, airports):
    """The map's layers from what extract() or Overpass gave."""
    frame = box(-REACH_KM, -REACH_KM, REACH_KM, REACH_KM)
    shore = [g for g in (way(flat, e) for e in have["coast"]) if g]
    wet = water(rings(have["water"], flat, frame), shore, frame)
    wet_shape = unary_union([Polygon([(x * UNIT_KM, y * UNIT_KM) for x, y in q]).buffer(0) for _, q in wet])
    layers = [(ROAD, LINE, roads(have["roads"], flat, frame)), (WATER, AREA, wet),
              (RIVER, LINE, rivers(have["rivers"], flat, frame, wet_shape)), (RUNWAY, LINE, runways(airports, flat)),
              (LIGHT, POINTS, lights(have["signals"], flat))]
    return [v for v in layers if v[2]]


def today():
    return int(datetime.date.today().strftime("%Y%m%d"))


def build(lat, lon, folder, cache, want_picture, pbf=None):
    area = area_of(lat, lon)
    flat = Flat(area[0] / 2, area[1] / 2)
    name = area_name(area)
    key = name[:-5]
    if cache:
        os.makedirs(cache, exist_ok=True)
    if pbf:
        have = extract(pbf, flat.boxes())
    else:
        have = {what: overpass(body, flat.boxes(), cache, key + "_" + what) for what, body in (
            ("roads", 'way[highway~"^(motorway|trunk|primary|secondary)$"]%(box)s;'),
            ("water", 'way[natural=water]%(box)s(if:length()>1200);relation[natural=water]%(box)s;'),
            ("coast", "way[natural=coastline]%(box)s;"),
            ("rivers", "way[waterway=river]%(box)s;"),
            ("signals", "node[highway=traffic_signals]%(box)s;"))}
    layers = layers_of(flat, have, runway_list(cache))
    out = pack(flat, layers, today())
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, name), "wb") as f:
        f.write(out)
    if want_picture:
        picture(layers, os.path.join(folder, key + ".png"))
    what = {ROAD: "roads", WATER: "water", RIVER: "rivers", RUNWAY: "runways", LIGHT: "lights"}
    print("%s: %d bytes. %s" % (name, len(out), ", ".join(
        "%s %d (%d bytes)" % (what[k], len(s), size(s)) for k, _, s in layers)))


def selftest():
    assert area_name(area_of(32.78, -96.80)) == "n330w0970.gdam"
    assert area_name(area_of(-33.87, 151.21)) == "s340e1510.gdam"
    assert area_name(area_of(51.75, 0.25)) == "n520e0005.gdam"  # halves go away from zero
    assert area_name(area_of(-0.1, -0.1)) == "n000e0000.gdam"
    assert area_of(-17, 179.9) == area_of(-17, -179.9)
    flat = Flat(-17.0, -180.0)
    assert len(flat.boxes()) == 2 and abs(flat(-17, 179.9)[0] + 0.1 * flat.kx) < 1e-6
    frame = box(-60, -60, 60, 60)
    # A coast going north has the sea on its right, the east; an island goes the other way round
    coast = [LineString([(0, -70), (0, 70)]), LineString([(20, 0), (30, 0), (30, 10), (20, 10), (20, 0)])]
    wet = unary_union(sea(coast, frame))
    assert wet.contains(Point(50, 50)) and not wet.contains(Point(-5, 0)) and not wet.contains(Point(25, 5))
    parts = [Polygon(p) for _, p in water([], coast, frame)]
    assert all(not p.interiors for p in parts)
    assert abs(sum(p.area for p in parts) * UNIT_KM ** 2 - (60 * 120 - 100)) < 10
    assert not sea([], frame)
    # Two lines 30 m apart are one road, and a branch still reaches it
    got = thin([LineString([(0, 0), (10, 0)]), LineString([(0, .03), (9, .03)]), LineString([(5, 0.01), (5, 6)])], Near(), .08)
    assert len(got) == 2 and min(got[1].distance(got[0]), 1) < 1e-9, got
    data = pack(Flat(33.0, -97.0), [(ROAD, LINE, [(1, [(0, 0), (5, -7)])])], 20261230)
    assert len(data) == 32 + 8 + 12 and zlib.crc32(data[32:]) == struct.unpack_from("<I", data, 24)[0]
    print("ok")


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("town", nargs="?", help="latitude,longitude")
    p.add_argument("folder", nargs="?", default=".")
    p.add_argument("--cache")
    p.add_argument("--extract", help="read this .osm.pbf file, not Overpass")
    p.add_argument("--picture", action="store_true")
    p.add_argument("--selftest", action="store_true")
    argv = sys.argv[1:]
    # argparse takes "-33.87,151.21" for an option
    a = p.parse_args([" " + v if v[:1] == "-" and v[1:2].isdigit() else v for v in argv])
    if a.selftest:
        return selftest()
    if not a.town:
        p.error("which town? latitude,longitude")
    lat, lon = (float(v) for v in a.town.split(","))
    build(lat, lon, a.folder, a.cache, a.picture, a.extract)


if __name__ == "__main__":
    main()
