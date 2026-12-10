#!/usr/bin/env python3
"""Pack the F1 circuit outlines into components/gameday/f1_circuits.h.

    python scripts/build_f1_circuits.py           # write the header
    python scripts/build_f1_circuits.py --check   # fail if the header is stale
    python scripts/build_f1_circuits.py --selftest

Reads scripts/data/f1/circuits.json: each circuit's outline in metres, in
lap order from the start/finish line the way the cars run, keyed by ESPN's
circuit id (the weekend's `circuit` in racing.h).

Each outline becomes the track map's own shape (F1Outline in
racing_page.h): a closed loop of points in a 256 by 256 box, the start and
finish line at point 0. The script

1. turns the outline by its `rotation_deg` (screen y pointing down), the
   turn the owner approved on the 64x64 sheet;
2. scales it so its longer side spans 0..255, keeping its shape;
3. simplifies it with Douglas-Peucker to within TOL box units (the track
   map draws the box about 62 LEDs wide, so 1 unit is about a quarter of an
   LED), keeping point 0, the start/finish line;
4. checks that a car placed by lap fraction on the simplified loop, the way
   the panel places it, lands within FRAC_TOL box units of where the full
   outline puts it, so the dots stay true to the real lap.

A point is two bytes. Every circuit's points sit in one array, and a small
table gives each circuit's first point and count.

The outlines are map data from OpenStreetMap, (c) OpenStreetMap
contributors, under the Open Database License 1.0; the start/finish line at
some circuits has another source (scripts/data/f1/README.md).
"""

import argparse
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "scripts" / "data" / "f1" / "circuits.json"
OUT = ROOT / "components" / "gameday" / "f1_circuits.h"

TOL = 1.0         # Douglas-Peucker tolerance, 256-box units
FRAC_TOL = 3.0    # how far a car may move from the full outline's spot, box units
MAX_POINTS = 160  # kF1TrackPts in racing_page.h


def turn(pts, deg):
    th = math.radians(deg)
    c, s = math.cos(th), math.sin(th)
    return [(x * c - y * s, x * s + y * c) for x, y in pts]


def to_box(pts, deg):
    """Metres (y north) to the 256 box (y down), turned by deg."""
    p = turn([(x, -y) for x, y in pts], deg)
    minx = min(x for x, _ in p)
    miny = min(y for _, y in p)
    span = max(max(x for x, _ in p) - minx, max(y for _, y in p) - miny)
    sc = 255.0 / span
    return [((x - minx) * sc, (y - miny) * sc) for x, y in p]


def seg_dist(p, a, b):
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    L = dx * dx + dy * dy
    if L == 0:
        return math.hypot(p[0] - ax, p[1] - ay)
    u = max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / L))
    return math.hypot(p[0] - ax - u * dx, p[1] - ay - u * dy)


def dp(pts, tol):
    """Douglas-Peucker on an open polyline; keeps both ends."""
    keep = [False] * len(pts)
    keep[0] = keep[-1] = True
    stack = [(0, len(pts) - 1)]
    while stack:
        i, j = stack.pop()
        best, k = -1.0, -1
        for m in range(i + 1, j):
            d = seg_dist(pts[m], pts[i], pts[j])
            if d > best:
                best, k = d, m
        if best > tol:
            keep[k] = True
            stack += [(i, k), (k, j)]
    return [p for p, kp in zip(pts, keep) if kp]


def simplify_loop(pts, tol):
    """The loop closed at point 0, simplified, without the repeated end."""
    return dp(pts + [pts[0]], tol)[:-1]


def cum(loop):
    out = [0.0]
    for i in range(1, len(loop) + 1):
        a, b = loop[i - 1], loop[i % len(loop)]
        out.append(out[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    return out


def at(loop, c, f):
    """Where lap fraction f is on a loop, as F1TrackFit::at works it out."""
    d = (f - math.floor(f)) * c[-1]
    i = 1
    while i < len(c) - 1 and c[i] < d:
        i += 1
    seg = c[i] - c[i - 1] or 1
    u = (d - c[i - 1]) / seg
    a, b = loop[i - 1], loop[i % len(loop)]
    return a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u


def frac_err(full, packed):
    cf, cp = cum(full), cum(packed)
    worst = 0.0
    for k in range(400):
        f = k / 400
        a, b = at(full, cf, f), at(packed, cp, f)
        worst = max(worst, math.hypot(a[0] - b[0], a[1] - b[1]))
    return worst


def pack(doc):
    """[(id, name, points as (x, y) bytes, worst lap-fraction error)]"""
    out = []
    for cid, c in doc["circuits"].items():
        full = to_box([tuple(p) for p in c["outline"]], c["rotation_deg"])
        loop = simplify_loop(full, TOL)
        q = []
        for x, y in loop:
            p = (int(round(x)), int(round(y)))
            if not q or q[-1] != p:
                q.append(p)
        if len(q) > 1 and q[-1] == q[0]:
            q.pop()
        if not 3 <= len(q) <= MAX_POINTS:
            raise SystemExit(f"{cid} {c['name']}: {len(q)} points, the track map takes 3 to {MAX_POINTS}")
        err = frac_err(full, [(float(x), float(y)) for x, y in q])
        if err > FRAC_TOL:
            raise SystemExit(f"{cid} {c['name']}: a car moves {err:.1f} box units from its place on the full outline")
        out.append((int(cid), c["name"], q, err))
    return out


def header(doc):
    rows = pack(doc)
    lines = [
        "// Generated by scripts/build_f1_circuits.py from scripts/data/f1/circuits.json.",
        "// Do not edit by hand: change the data and rerun the script.",
        "//",
        "// Map data (c) OpenStreetMap contributors, under the Open Database License 1.0",
        "// (https://www.openstreetmap.org/copyright). Start/finish lines: see",
        "// scripts/data/f1/README.md for the circuits where it has another source.",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        '#include "racing_page.h"',
        "",
        "namespace espn {",
        "",
        "struct F1CircuitRow {",
        "  uint32_t id;      // ESPN's circuit id",
        "  uint16_t first;   // its first point in kF1CircuitPts",
        "  uint8_t n;        // points in its loop",
        "};",
        "",
        "// Every circuit's loop, one after another: x and y in a 256 by 256 box,",
        "// the start/finish line first, in the direction the cars run.",
        "inline constexpr uint8_t kF1CircuitPts[][2] = {",
    ]
    table = []
    first = 0
    for cid, name, q, _ in rows:
        lines.append(f"    // {cid} {name}")
        for i in range(0, len(q), 8):
            lines.append("    " + " ".join(f"{{{x}, {y}}}," for x, y in q[i:i + 8]))
        table.append(f"    {{{cid}, {first}, {len(q)}}},  // {name}")
        first += len(q)
    lines += ["};", "", f"inline constexpr F1CircuitRow kF1Circuits[] = {{"] + table + [
        "};",
        "",
        "// The circuit's own outline, or the generic one for a circuit not here",
        "// (a new venue before the data has it, or no circuit id yet).",
        "inline F1Outline f1_circuit_outline(uint32_t id) {",
        "  for (const F1CircuitRow &r : kF1Circuits)",
        "    if (r.id == id && id != 0) {",
        "      F1Outline o;",
        "      o.pt = &kF1CircuitPts[r.first];",
        "      o.n = r.n;",
        "      return o;",
        "    }",
        "  return f1_generic_outline();",
        "}",
        "",
        "}  // namespace espn",
        "",
    ]
    return "\n".join(lines), rows


def selftest():
    # A square loop with a point on each straight: the straights' points go,
    # the corners and point 0 stay.
    sq = [(0, 0), (50, 0), (100, 0), (100, 50), (100, 100), (50, 100), (0, 100), (0, 50)]
    assert simplify_loop(sq, 1.0) == [(0, 0), (100, 0), (100, 100), (0, 100)], simplify_loop(sq, 1.0)
    # Point 0 stays even on a straight.
    sq2 = sq[1:] + sq[:1]
    assert simplify_loop(sq2, 1.0)[0] == (50, 0)
    # Halfway round a square is the opposite corner.
    c = cum([(0, 0), (100, 0), (100, 100), (0, 100)])
    assert at([(0, 0), (100, 0), (100, 100), (0, 100)], c, 0.5) == (100.0, 100.0)
    # A loop of metres with north up turns into y pointing down.
    b = to_box([(0, 0), (10, 0), (10, 10), (0, 10)], 0)
    assert b[0] == (0.0, 255.0) and b[3] == (0.0, 0.0), b
    # Turning by 90 keeps the size.
    b = to_box([(0, 0), (20, 0), (20, 10), (0, 10)], 90)
    assert abs(max(x for x, _ in b) - 127.5) < 1e-9 and abs(max(y for _, y in b) - 255.0) < 1e-9, b
    print("build_f1_circuits selftest: ok")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        selftest()
        return
    text, rows = header(json.loads(DATA.read_text(encoding="utf-8")))
    pts = sum(len(q) for _, _, q, _ in rows)
    if a.check:
        if not OUT.exists() or OUT.read_text(encoding="utf-8") != text:
            sys.exit(f"{OUT.relative_to(ROOT)} is stale: run python3 scripts/build_f1_circuits.py")
        print(f"{OUT.relative_to(ROOT)} matches its data ({len(rows)} circuits)")
        return
    OUT.write_text(text, encoding="utf-8", newline="\n")
    for cid, name, q, err in rows:
        print(f"{cid:>5} {name[:32]:32} {len(q):3} points  worst car shift {err:.1f} box units")
    print(f"{len(rows)} circuits, {pts} points, {pts * 2 + len(rows) * 8} bytes")


if __name__ == "__main__":
    main()
