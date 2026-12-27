#!/usr/bin/env python3
"""Pack the race track outlines into components/gameday/race_tracks.h.

    python scripts/build_race_tracks.py           # write the header
    python scripts/build_race_tracks.py --check   # fail if the header is stale
    python scripts/build_race_tracks.py --selftest

Reads scripts/data/race_tracks/circuits.json: each track's outline in metres,
in lap order from the start/finish line the way the cars run. ESPN's feeds
for NASCAR and IndyCar name no track, only the race ("NASCAR Cup Series at
Talladega"), so each track also has the `words` that pick it from a race's
name, for each series that races there. A track F1 races on too has its
circuit's id in scripts/data/f1/circuits.json (`f1_circuit`) and no outline of
its own.

The outlines are packed the way build_f1_circuits.py packs the F1 ones (a
closed loop in a 256 by 256 box, y pointing down, the start/finish line at
point 0), with its Douglas-Peucker and its check that a car placed by lap
fraction stays within FRAC_TOL box units of its place on the full outline.
An oval is all curves, so where TOL leaves fewer than MIN_POINTS the
tolerance is tightened until the turns look round.

A series' words are tried in the file's order and the first one in the name
wins, so a track whose race name holds another track's word comes first
("Clash at Bowman Gray" before CLASH, which is Daytona). The script fails if
a race listed in the file (`races`) finds the wrong track.

The outlines are map data from OpenStreetMap, (c) OpenStreetMap
contributors, under the Open Database License 1.0; the start/finish line at
most tracks has another source (scripts/data/race_tracks/README.md).
"""

import argparse
import json
import math
import re
import sys
from pathlib import Path

import build_f1_circuits
from build_f1_circuits import FRAC_TOL, TOL, frac_err, simplify_loop, to_box

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "scripts" / "data" / "race_tracks" / "circuits.json"
OUT = ROOT / "components" / "gameday" / "race_tracks.h"

# Each series: its key in the data, its name in the header, its off switch
SERIES = [("nascar", "Nascar", "LEAGUE_NASCAR"), ("indycar", "Indycar", "LEAGUE_INDYCAR")]

MIN_POINTS = 24
MAX_POINTS = 64  # kShowPts in racing_show.h


def pack_loop(full, name):
    """The outline in the 256 box, simplified: (points as (x, y) bytes, worst lap-fraction error)."""
    tol = TOL
    while True:
        q = []
        for x, y in simplify_loop(full, tol):
            p = (int(round(x)), int(round(y)))
            if not q or q[-1] != p:
                q.append(p)
        if len(q) > 1 and q[-1] == q[0]:
            q.pop()
        if len(q) >= MIN_POINTS or tol < 0.3:
            break
        tol *= 0.9
    if not 3 <= len(q) <= MAX_POINTS:
        raise SystemExit(f"{name}: {len(q)} points, the page takes 3 to {MAX_POINTS}")
    err = frac_err(full, [(float(x), float(y)) for x, y in q])
    if err > FRAC_TOL:
        raise SystemExit(f"{name}: a car moves {err:.1f} box units from its place on the full outline")
    return q, err


def plain_oval():
    """Two straights and two half circles, for a race at a track not here."""
    pts = [(128, 191), (191, 191)]
    pts += [(191 + 64 * math.sin(math.radians(a)), 128 + 63 * math.cos(math.radians(a))) for a in range(18, 180, 18)]
    pts += [(191, 65), (64, 65)]
    pts += [(64 - 64 * math.sin(math.radians(a)), 128 - 63 * math.cos(math.radians(a))) for a in range(18, 180, 18)]
    pts += [(64, 191)]
    return [(int(round(x)), int(round(y))) for x, y in pts]


def fold(race):
    """A race's name as detail::f1_upper (racing.h) leaves it."""
    return " ".join(re.sub(r"[^A-Z0-9 .'-]", "", race.upper()).split())


def track_words(doc, series):
    """[(word, track's key)]"""
    return [(w, k) for k, c in doc["circuits"].items() for w in c["words"].get(series, [])]


def find(words, race):
    up = fold(race)
    return next((k for w, k in words if w in up), None)


def check_words(doc, series):
    words = track_words(doc, series)
    for k, c in doc["circuits"].items():
        own = c["words"].get(series, [])
        for w in own:
            if w != fold(w):
                raise SystemExit(f"{c['name']}: {w!r} never matches, write it as {fold(w)!r}")
        for name in c["races"].get(series, []) + own:
            if find(words, name) != k:
                raise SystemExit(f"{c['name']}: {name!r} finds another track; mind the order of the file")
    return words


def pack(doc):
    """[(key, name, points as (x, y) bytes, worst lap-fraction error)], F1's own circuits left out."""
    out = []
    for key, c in doc["circuits"].items():
        if "f1_circuit" in c:
            continue
        full = to_box([tuple(p) for p in c["outline"]], c["rotation_deg"])
        out.append((key, c["name"], *pack_loop(full, c["name"])))
    return out


def points_name(key):
    return "kTrack" + "".join(w.capitalize() for w in key.split("_"))


def f1_points(doc):
    """{a track's key: where f1_circuits.h has its points, and how many}"""
    want = {c["f1_circuit"]: k for k, c in doc["circuits"].items() if "f1_circuit" in c}
    out, first = {}, 0
    for cid, name, q, _ in build_f1_circuits.pack(json.loads(build_f1_circuits.DATA.read_text(encoding="utf-8"))):
        if str(cid) in want:
            if len(q) > MAX_POINTS:
                raise SystemExit(f"{name}: {len(q)} points, the page takes 3 to {MAX_POINTS}")
            out[want[str(cid)]] = (f"&kF1CircuitPts[{first}]", len(q))
        first += len(q)
    return out


def header(doc):
    rows = pack(doc)
    where = {key: (points_name(key), len(q)) for key, _, q, _ in rows}
    where.update(f1_points(doc))
    oval = plain_oval()
    lines = [
        "// Generated by scripts/build_race_tracks.py from scripts/data/race_tracks/circuits.json.",
        "// Do not edit by hand: change the data and rerun the script.",
        "//",
        "// Map data (c) OpenStreetMap contributors, under the Open Database License 1.0",
        "// (https://www.openstreetmap.org/copyright). Start/finish lines: see",
        "// scripts/data/race_tracks/README.md for the tracks where it has another source.",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        '#include "f1_circuits.h"',
        '#include "race_art.h"',
        "",
        "#if RACING_BOARDS()",
        "",
        "namespace espn {",
        "",
        "// Each track's loop: x and y in a 256 by 256 box, the start/finish line first,",
        "// in the direction the cars run. The front stretch is along the bottom where",
        "// the track's shape lets it. One no series below uses takes no flash.",
    ]
    for name, title, q in [(points_name(k), t, q) for k, t, q, _ in rows] + [("kTrackOval", "Any other track: a plain oval", oval)]:
        lines += [f"// {title}", f"inline constexpr uint8_t {name}[][2] = {{"]
        for i in range(0, len(q), 8):
            lines.append("    " + " ".join(f"{{{x}, {y}}}," for x, y in q[i:i + 8]))
        lines.append("};")
    lines += [
        "",
        "// A series' tracks: the first word in the race's name picks one, so the order",
        "// matters (Bowman Gray comes before CLASH), and the last is any other track.",
    ]
    counts = {}
    for series, name, switch in SERIES:
        words = check_words(doc, series)
        lines += [f"#if {switch}()", f"inline constexpr RaceTrack k{name}Tracks[] = {{"]
        for w, k in words:
            road = "true" if doc["circuits"][k]["road_course"] else "false"
            lines.append(f'    {{"{w}", {where[k][0]}, {where[k][1]}, {road}}},')
        lines += [f'    {{"", kTrackOval, {len(oval)}, false}},', "};", "#endif"]
        used = {k for _, k in words}
        pts = sum(where[k][1] for k in used if not where[k][0].startswith("&")) + len(oval)
        counts[series] = (len(used), pts * 2 + (len(words) + 1) * 12 + sum(len(w) + 1 for w, _ in words))
    lines += [
        "",
        "// The track a race is on, from the board's name for it (\"TALLADEGA\").",
        "inline const RaceTrack &race_track(const RaceTrack *t, const char *race) {",
        "  char up[64];",
        '  detail::f1_upper(up, sizeof(up), race != nullptr ? race : "");',
        "  while (strstr(up, t->word) == nullptr)  // the last one's is \"\"",
        "    t++;",
        "  return *t;",
        "}",
        "",
        "}  // namespace espn",
        "",
        "#endif  // RACING_BOARDS()",
        "",
    ]
    return "\n".join(lines), rows, counts


def selftest():
    # A circle of 400 m keeps enough points to look round, and point 0.
    ring = [(200 * math.sin(math.radians(a)), -200 * math.cos(math.radians(a))) for a in range(0, 360, 3)]
    q, err = pack_loop(to_box(ring, 0), "ring")
    assert MIN_POINTS <= len(q) <= MAX_POINTS and err < 1.5, (len(q), err)
    assert q[0] == (128, 255) or q[0] == (127, 255), q[0]
    # The plain oval starts at the middle of the bottom straight and goes right.
    o = plain_oval()
    assert o[0] == (128, 191) and o[1][0] > o[0][0] and MIN_POINTS - 4 <= len(o) <= MAX_POINTS, o
    assert all(0 <= x <= 255 and 0 <= y <= 255 for x, y in o)
    # The name as the panel folds it, and the first word wins.
    assert fold("Chicago (Street)") == "CHICAGO STREET" and fold("Duel  #1") == "DUEL 1"
    words = [("BOWMAN GRAY", "a"), ("CLASH", "b")]
    assert find(words, "Clash at Bowman Gray") == "a" and find(words, "Wheatley Vodka Clash") == "b"
    assert find(words, "NASCAR Cup Series at Nowhere") is None
    # A word another track's race name holds is caught.
    bad = {"circuits": {"a": {"name": "A", "words": {"nascar": ["CLASH"]}, "races": {}},
                        "b": {"name": "B", "words": {"nascar": ["BOWMAN GRAY"]}, "races": {"nascar": ["Clash at Bowman Gray"]}}}}
    try:
        check_words(bad, "nascar")
    except SystemExit:
        pass
    else:
        raise AssertionError("a race that finds the wrong track passed")
    # Another series' words are its own.
    assert check_words(bad, "indycar") == []
    assert points_name("las_vegas") == "kTrackLasVegas"
    print("build_race_tracks selftest: ok")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        selftest()
        return
    text, rows, counts = header(json.loads(DATA.read_text(encoding="utf-8")))
    if a.check:
        if not OUT.exists() or OUT.read_text(encoding="utf-8") != text:
            sys.exit(f"{OUT.relative_to(ROOT)} is stale: run python3 scripts/build_race_tracks.py")
        print(f"{OUT.relative_to(ROOT)} matches its data ({len(rows)} tracks)")
        return
    OUT.write_text(text, encoding="utf-8", newline="\n")
    for key, name, q, err in rows:
        print(f"{key:17} {name[:42]:42} {len(q):3} points  worst car shift {err:.1f} box units")
    for series, (tracks, size) in counts.items():
        print(f"{series}: {tracks} tracks and the plain oval, {size} bytes")


if __name__ == "__main__":
    main()
