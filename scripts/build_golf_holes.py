#!/usr/bin/env python3
"""Pack real golf hole shapes into components/gameday/golf_holes.h.

    python scripts/build_golf_holes.py           # write the header
    python scripts/build_golf_holes.py --check   # fail if the header is stale

Reads every processed course in scripts/data/golf/*.json (the format the
golf mockup's osm_course.py writes: holes with a center line, and the
course's greens, tees, bunkers, water and streams in 0..1 course space) and
packs each hole into a few bytes a point:

- the center line, tee first and green last;
- the green the line ends on and the tee it starts from;
- the bunkers and water nearest the hole, up to BUNKERS_PER_HOLE and
  WATER_PER_HOLE of them;
- any stream that passes near the hole.

Fairways are not packed: the JSON keeps them, but the drawing makes a
fairway as a band along the center line, which reads better at panel size
than OpenStreetMap's outlines.

A hole whose center line ends with no green near it, or starts with no tee
near it, packs without that outline, and the script prints a warning naming
the hole, so a new course's gaps show when it is added.

A course's `espn_course_id` is ESPN's id for that course (the `courses`
list in its golf leaderboard), so the panel can pick the shapes for the
course an event is played on. 0 means not known.

A point is two bytes, x and y in 0..255 for 0..1 of the course box. An
outline is simplified with Douglas-Peucker to at most OUTLINE_POINTS points,
or up to OUTLINE_MAX for one that six can't follow (a lake wrapped round a
fairway would otherwise cover it), a stream to at most STREAM_POINTS. Each shape is stored once per course and
holes refer to it by index, so a creek beside three holes costs its points
once.

The shapes are map data from OpenStreetMap, (c) OpenStreetMap contributors,
under the Open Database License 1.0. Anything drawn from them shows that
credit where an owner can see it (scripts/data/golf/README.md).
"""

import argparse
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "scripts" / "data" / "golf"
OUT = ROOT / "components" / "gameday" / "golf_holes.h"

OUTLINE_POINTS = 6
# A big or winding outline (a lake wrapped round a fairway) gets more points
# when OUTLINE_POINTS would stray more than OUTLINE_TOL (course space) from
# OpenStreetMap's, or cross itself: up to OUTLINE_MAX, the most the drawing
# code holds (kMaxOutline in golf_shots.h, kMaxPts in golf_coursemap_draw.h).
OUTLINE_MAX = 16
OUTLINE_TOL = 0.006
STREAM_POINTS = 10
LINE_POINTS = 8
BUNKERS_PER_HOLE = 4
WATER_PER_HOLE = 2
# How far (in course space) a bunker, pond or stream may be from a hole's
# center line and still belong to it.
NEAR = 0.04

KINDS = {"green": 0, "tee": 1, "bunker": 2, "water": 3, "stream": 4}


def q(v):
    """0..1 to a byte, clamped."""
    return max(0, min(255, int(round(v * 255))))


def seg_dist(p, a, b):
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    L2 = dx * dx + dy * dy
    t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / L2))
    return math.dist(p, (ax + t * dx, ay + t * dy))


def line_dist(p, line):
    return min(seg_dist(p, a, b) for a, b in zip(line, line[1:])) if len(line) > 1 else math.dist(p, line[0])


def dp(points, eps):
    """Douglas-Peucker on an open polyline."""
    if len(points) <= 2:
        return list(points)
    a, b = points[0], points[-1]
    best, idx = -1.0, 0
    for i in range(1, len(points) - 1):
        d = seg_dist(points[i], a, b)
        if d > best:
            best, idx = d, i
    if best <= eps:
        return [a, b]
    return dp(points[: idx + 1], eps)[:-1] + dp(points[idx:], eps)


def simplify(points, limit, closed):
    """Fewest points at or under `limit`, by raising the tolerance."""
    pts = [tuple(p) for p in points]
    if closed and len(pts) > 1 and pts[0] == pts[-1]:
        pts = pts[:-1]
    if len(pts) <= limit:
        return pts
    if closed:
        # split at the point farthest from the first, so both halves are open
        far = max(range(len(pts)), key=lambda i: math.dist(pts[0], pts[i]))
        halves = (pts[: far + 1], pts[far:] + [pts[0]])
    eps = 0.0005
    while True:
        if closed:
            out = dp(halves[0], eps)[:-1] + dp(halves[1], eps)[:-1]
        else:
            out = dp(pts, eps)
        if len(out) <= limit:
            return out
        eps *= 1.3


def ring_dist(p, ring):
    """Distance from p to a closed outline's edges."""
    return min(seg_dist(p, ring[i - 1], ring[i]) for i in range(len(ring)))


def crosses_itself(ring):
    """True when two edges of a closed outline cross, once packed to bytes."""
    pts = [(q(x), q(y)) for x, y in ring]
    n = len(pts)

    def side(a, b, c):
        v = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        return (v > 0) - (v < 0)

    for i in range(n):
        a, b = pts[i], pts[(i + 1) % n]
        for j in range(i + 2, n):
            if i == 0 and j == n - 1:
                continue
            c, d = pts[j], pts[(j + 1) % n]
            if side(a, b, c) * side(a, b, d) < 0 and side(c, d, a) * side(c, d, b) < 0:
                return True
    return False


def simplify_outline(points):
    """OUTLINE_POINTS, or more up to OUTLINE_MAX until the outline keeps
    within OUTLINE_TOL of OpenStreetMap's and doesn't cross itself."""
    raw = [tuple(p) for p in points]
    limit = OUTLINE_POINTS
    out = simplify(raw, limit, True)
    while limit < OUTLINE_MAX and (
        crosses_itself(out) or max(ring_dist(p, out) for p in raw) > OUTLINE_TOL
    ):
        limit += 1
        out = simplify(raw, limit, True)
    return out


def centroid(ring):
    return (sum(p[0] for p in ring) / len(ring), sum(p[1] for p in ring) / len(ring))


def pack_course(course):
    holes = course["holes"]
    shapes = course.get("shapes", {})
    lines = {h["n"]: [tuple(p) for p in h["line"]] for h in holes}

    table = []           # (kind, points)
    index = {}           # (kind, ring number) -> table index

    def ref(kind, i, limit, closed):
        key = (kind, i)
        if key not in index:
            index[key] = len(table)
            pts = simplify_outline(shapes[kind][i]) if closed else simplify(shapes[kind][i], limit, closed)
            table.append((kind, pts))
        return index[key]

    def nearest_hole(c):
        return min(lines, key=lambda n: line_dist(c, lines[n]))

    refs = {n: [] for n in lines}
    missing = []
    for n, line in lines.items():
        for kind, end in (("green", line[-1]), ("tee", line[0])):
            rings = shapes.get(kind, [])
            if rings:
                i = min(range(len(rings)), key=lambda i: math.dist(end, centroid(rings[i])))
                if math.dist(end, centroid(rings[i])) <= NEAR * 2:
                    refs[n].append(ref(kind, i, OUTLINE_POINTS, True))
                    continue
            missing.append(f"{n} has no {kind}")
    for kind, cap in (("bunker", BUNKERS_PER_HOLE), ("water", WATER_PER_HOLE)):
        near = {n: [] for n in lines}
        for i, ring in enumerate(shapes.get(kind, [])):
            c = centroid(ring)
            n = nearest_hole(c)
            d = line_dist(c, lines[n])
            if d <= NEAR:
                near[n].append((d, i))
        for n in lines:
            for _, i in sorted(near[n])[:cap]:
                refs[n].append(ref(kind, i, OUTLINE_POINTS, True))
    for i, s in enumerate(shapes.get("stream", [])):
        for n, line in lines.items():
            if any(line_dist(p, line) <= NEAR for p in s):
                refs[n].append(ref("stream", i, STREAM_POINTS, False))

    return holes, lines, table, refs, missing


def c_name(stem):
    return "".join(ch if ch.isalnum() else "_" for ch in stem.lower())


def render(courses):
    out = []
    w = out.append
    w("// Generated by scripts/build_golf_holes.py from scripts/data/golf/*.json. Do not edit.")
    w("// Map data (c) OpenStreetMap contributors, ODbL 1.0 (openstreetmap.org/copyright).")
    w("// Anything drawn from these shapes shows that credit where an owner can see it.")
    w("//")
    w("// A point is two bytes, x and y in 0..255 for 0..1 of the course box (y down).")
    w("// The box is `aspect_milli / 1000` times as wide as it is tall. Each shape is")
    w("// stored once per course; a hole lists the shapes it uses by index. Fairways")
    w("// are not packed: draw them as a band along the center line.")
    w("#pragma once")
    w("")
    w("#include <cstddef>")
    w("#include <cstdint>")
    w("")
    w("namespace golf {")
    w("")
    w("enum class ShapeKind : uint8_t { GREEN = 0, TEE = 1, BUNKER = 2, WATER = 3, STREAM = 4 };")
    w("")
    w("struct PackedPoint {")
    w("  uint8_t x;")
    w("  uint8_t y;")
    w("};")
    w("")
    w("// A closed outline, or an open line for a stream.")
    w("struct PackedShape {")
    w("  uint16_t first;  // into the course's points")
    w("  uint8_t count;")
    w("  ShapeKind kind;")
    w("};")
    w("")
    w("struct PackedHole {")
    w("  uint8_t number;")
    w("  uint8_t par;")
    w("  uint16_t line_first;  // center line, into the course's points")
    w("  uint8_t line_count;")
    w("  uint8_t ref_count;")
    w("  uint16_t ref_first;  // into the course's shape refs")
    w("};")
    w("")
    w("struct PackedCourse {")
    w("  const char *key;")
    w("  const char *name;")
    w("  uint16_t aspect_milli;")
    w("  uint8_t hole_count;")
    w("  const PackedHole *holes;")
    w("  const PackedShape *shapes;")
    w("  const uint8_t *refs;")
    w("  const PackedPoint *points;")
    w("  uint32_t espn_course_id;  // ESPN's id for the course, 0 if not known")
    w("};")
    w("")
    w("// The step between two packed values, in 0..1 course space.")
    w("constexpr float kPackStep = 1.0f / 255.0f;")
    w("")
    w("inline float unpack(uint8_t v) { return v * kPackStep; }")
    w("")
    keys = []
    sizes = []
    for stem, course in courses:
        holes, lines, table, refs, missing = pack_course(course)
        for m in missing:
            print(f"warning: {stem}: hole {m} near its end of the center line", file=sys.stderr)
        name = c_name(stem)
        keys.append((stem, name, course))
        points = []
        hole_rows = []
        ref_list = []
        for h in holes:
            line = lines[h["n"]]
            if len(line) > LINE_POINTS:
                line = simplify(line, LINE_POINTS, False)
            first = len(points)
            points += line
            hole_rows.append((h["n"], h["par"], first, len(line), len(refs[h["n"]]), len(ref_list)))
            ref_list += refs[h["n"]]
        shape_rows = []
        for kind, pts in table:
            shape_rows.append((len(points), len(pts), kind))
            points += pts
        if len(points) > 0xFFFF or len(table) > 255:
            raise SystemExit(f"{stem}: too many points or shapes to pack")
        size = len(points) * 2 + len(hole_rows) * 8 + len(shape_rows) * 4 + len(ref_list)
        sizes.append((stem, size))
        w(f"// {course['name']}: {len(holes)} holes, {len(table)} shapes, {len(points)} points, "
          f"{size} bytes. {course.get('source', '')}")
        w(f"inline constexpr PackedPoint k_{name}_points[] = {{")
        for i in range(0, len(points), 8):
            w("    " + " ".join(f"{{{q(x)}, {q(y)}}}," for x, y in points[i:i + 8]))
        w("};")
        w(f"inline constexpr PackedShape k_{name}_shapes[] = {{")
        for first, count, kind in shape_rows:
            w(f"    {{{first}, {count}, ShapeKind::{kind.upper()}}},")
        w("};")
        w(f"inline constexpr uint8_t k_{name}_refs[] = {{")
        for i in range(0, len(ref_list), 16):
            w("    " + " ".join(f"{r}," for r in ref_list[i:i + 16]))
        w("};")
        w(f"inline constexpr PackedHole k_{name}_holes[] = {{")
        for n, par, first, count, rc, rf in hole_rows:
            w(f"    {{{n}, {par}, {first}, {count}, {rc}, {rf}}},")
        w("};")
        w("")
    w("inline constexpr PackedCourse kCourses[] = {")
    for stem, name, course in keys:
        nm = course["name"].replace('"', '\\"')
        w(f'    {{"{stem}", "{nm}", {int(round(course["aspect"] * 1000))}, '
          f"{len(course['holes'])}, k_{name}_holes, k_{name}_shapes, k_{name}_refs, k_{name}_points, "
          f"{int(course.get('espn_course_id', 0))}}},")
    w("};")
    w("inline constexpr size_t kCourseCount = sizeof(kCourses) / sizeof(kCourses[0]);")
    w("")
    w("// The course ESPN calls `espn_course_id`, or nullptr: draw a hole made from")
    w("// par and yards then (golf_hole_gen.h).")
    w("inline const PackedCourse *find_course_by_espn_id(uint32_t espn_course_id) {")
    w("  if (espn_course_id == 0) return nullptr;")
    w("  for (const PackedCourse &c : kCourses) {")
    w("    if (c.espn_course_id == espn_course_id) return &c;")
    w("  }")
    w("  return nullptr;")
    w("}")
    w("")
    w("}  // namespace golf")
    return "\n".join(out) + "\n", sizes


def load():
    courses = []
    for path in sorted(DATA.glob("*.json")):
        stem = path.stem
        if stem.endswith("_osm"):
            stem = stem[: -len("_osm")]
        courses.append((stem, json.loads(path.read_text(encoding="utf-8"))))
    if not courses:
        raise SystemExit(f"no courses in {DATA}")
    return courses


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true", help="fail if the header is stale")
    args = ap.parse_args()
    text, sizes = render(load())
    if args.check:
        have = OUT.read_text(encoding="utf-8") if OUT.exists() else ""
        if have != text:
            print(f"{OUT.relative_to(ROOT)} is stale: run python scripts/build_golf_holes.py", file=sys.stderr)
            return 1
        print(f"{OUT.relative_to(ROOT)} is up to date")
        return 0
    OUT.write_text(text, encoding="utf-8", newline="\n")
    for stem, size in sizes:
        print(f"{stem}: {size} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
