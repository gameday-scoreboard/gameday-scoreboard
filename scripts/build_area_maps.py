#!/usr/bin/env python3
"""Make the map of every area in whole countries (build_area_map.py does one).

    python3 scripts/build_area_maps.py work/ out/ us.osm.pbf canada.osm.pbf --beside mexico.osm.pbf

The country files come from download.geofabrik.de. `--beside` files fill in
the far side of a border and get no maps of their own. An area gets a map when
a road or a town is in it, and the map has a road or a runway.

Needs osmium-tool (`apt install osmium-tool`) and pyosmium. The steps' files
stay in the work folder, and a second run goes on from the last finished one:
give new country files a new folder. A map already in the out folder is kept.

Map data (c) OpenStreetMap contributors, Open Database License 1.0.
"""

import argparse
import json
import math
import multiprocessing
import os
import subprocess
import sys
import time

import build_area_map as one

WANTED = ["n/highway=traffic_signals", "n/place=city,town,village,hamlet",
          "w/highway=" + ",".join(one.ROADS), "w/natural=coastline", "wr/natural=water", "w/waterway=river"]
BLOCK = 8  # half degrees along a side: 64 areas are cut from a block's file at once


def osmium(out, *args):
    """One osmium-tool step. The file gets its name when it is whole."""
    if os.path.exists(out):
        return out
    part = os.path.join(os.path.dirname(out), "part-" + os.path.basename(out))
    began = time.time()
    subprocess.run(["osmium", *args, "--overwrite", "--no-progress", "-o", part], check=True)
    os.replace(part, out)
    print("%s: %d MB, %d s" % (os.path.basename(out), os.path.getsize(out) >> 20, time.time() - began), flush=True)
    return out


def areas_in(path):
    """The areas with a road or a town in them."""
    import osmium as py

    got = set()
    both = py.osm.NODE | py.osm.WAY
    wanted = py.filter.TagFilter(*(("highway", v) for v in one.ROADS),
                                 *(("place", v) for v in ("city", "town", "village", "hamlet")))
    for o in py.FileProcessor(path, both).with_locations().with_filter(wanted):
        if o.is_node():
            got.add(one.area_of(o.location.lat, o.location.lon))
        else:
            got.update(one.area_of(n.lat, n.lon) for n in o.nodes if n.location.valid())
    return got


def cut(source, folder, boxes):
    """A file for each (name, west, south, east, north), whole lakes included."""
    config = os.path.join(folder, "cut.json")
    with open(config, "w") as f:
        json.dump({"directory": folder, "extracts": [{"output": n + ".osm.pbf", "bbox": list(b)} for n, *b in boxes]}, f)
    subprocess.run(["osmium", "extract", "--strategy", "smart", "--config", config, "--overwrite", "--no-progress",
                    source], check=True)


def around(area):
    return one.Flat(area[0] / 2, area[1] / 2).boxes()


def block_box(areas):
    boxes = [b for a in areas for b in around(a)]
    return min(b[1] for b in boxes), min(b[0] for b in boxes), max(b[3] for b in boxes), max(b[2] for b in boxes)


def block(job):
    """Every map of one block. Returns what each came to: bytes, 0 for no map, or the error."""
    name, areas, work, out, airports = job
    folder = os.path.join(work, name)
    os.makedirs(folder, exist_ok=True)
    got = {}
    try:
        # A cut's memory is the highest id times the areas cut at once: with the ids
        # made small again and 16 at a time it stays under a gigabyte, not 4
        source = os.path.join(folder, "block.osm.pbf")
        subprocess.run(["osmium", "renumber", "--overwrite", "--no-progress", "-o", source,
                        os.path.join(work, "blocks", name + ".osm.pbf")], check=True)
        # The two sides of the 180th meridian are two boxes, so two files
        boxes = [("%s-%d" % (one.area_name(a)[:-5], i), b[1], b[0], b[3], b[2])
                 for a in areas for i, b in enumerate(around(a))]
        for i in range(0, len(boxes), 16):
            cut(source, folder, boxes[i:i + 16])
        os.remove(source)
    except subprocess.CalledProcessError as e:
        return {one.area_name(a): "cutting block %s: %s" % (name, e) for a in areas}
    for a in areas:
        file = one.area_name(a)
        paths = [os.path.join(folder, "%s-%d.osm.pbf" % (file[:-5], i)) for i in range(len(around(a)))]
        try:
            have = {}
            for p in paths:
                for what, v in one.extract(p, around(a)).items():
                    have.setdefault(what, []).extend(v)
            flat = one.Flat(a[0] / 2, a[1] / 2)
            layers = one.layers_of(flat, have, airports)
            if not any(k in (one.ROAD, one.RUNWAY) for k, _, _ in layers):
                got[file] = 0
            else:
                data = one.pack(flat, layers, one.today())
                with open(os.path.join(out, file + ".part"), "wb") as f:
                    f.write(data)
                os.replace(os.path.join(out, file + ".part"), os.path.join(out, file))
                got[file] = len(data)
        except (Exception, SystemExit) as e:  # one bad area must not stop the rest
            got[file] = "%s: %s" % (type(e).__name__, e)
        for p in paths:
            os.remove(p)
    return got


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("work")
    p.add_argument("out")
    p.add_argument("country", nargs="+")
    p.add_argument("--beside", action="append", default=[])
    p.add_argument("--jobs", type=int, default=4)
    a = p.parse_args()
    os.makedirs(os.path.join(a.work, "blocks"), exist_ok=True)
    os.makedirs(a.out, exist_ok=True)

    small = [osmium(os.path.join(a.work, "small-" + os.path.basename(f)), "tags-filter", f, *WANTED)
             for f in a.country + a.beside]
    listed = os.path.join(a.work, "areas.json")
    if not os.path.exists(listed):
        found = sorted(set().union(*(areas_in(f) for f in small[:len(a.country)])))
        with open(listed, "w") as f:
            json.dump(found, f)
    with open(listed) as f:
        areas = [tuple(v) for v in json.load(f)]
    # osmium extract's memory goes by the highest id, so the ids are made small first
    every = osmium(os.path.join(a.work, "merged.osm.pbf"), "merge", *small)
    every = osmium(os.path.join(a.work, "every.osm.pbf"), "renumber", every)

    todo = [v for v in areas if not os.path.exists(os.path.join(a.out, one.area_name(v)))]
    print("%d areas, %d to make" % (len(areas), len(todo)), flush=True)
    blocks = {}
    for v in todo:
        blocks.setdefault((math.floor(v[0] / BLOCK), math.floor(v[1] / BLOCK)), []).append(v)
    names = {k: "b%d_%d" % k for k in blocks}
    missing = [k for k in blocks if not os.path.exists(os.path.join(a.work, "blocks", names[k] + ".done"))]
    for i in range(0, len(missing), 40):
        began = time.time()
        cut(every, os.path.join(a.work, "blocks"), [(names[k], *block_box(blocks[k])) for k in missing[i:i + 40]])
        for k in missing[i:i + 40]:
            open(os.path.join(a.work, "blocks", names[k] + ".done"), "w").close()
        print("blocks: %d of %d, %d s" % (min(i + 40, len(missing)), len(missing), time.time() - began), flush=True)

    airports = one.runway_list(a.work)
    jobs = [(names[k], blocks[k], a.work, a.out, airports) 
            for k in sorted(blocks, key=lambda k: (k[0] * BLOCK >= 98, -len(blocks[k])))]  # the far north last
    made, empty, bad, began = 0, 0, {}, time.time()
    with multiprocessing.Pool(a.jobs, maxtasksperchild=4) as pool:
        for n, got in enumerate(pool.imap_unordered(block, jobs), 1):
            for file, v in got.items():
                if isinstance(v, str):
                    bad[file] = v
                    print("FAILED %s: %s" % (file, v), flush=True)
                elif v:
                    made += 1
                else:
                    empty += 1
            print("%d of %d blocks: %d maps, %d without a road or runway, %d failed, %d s" % (
                n, len(jobs), made, empty, len(bad), time.time() - began), flush=True)
    if bad:
        sys.exit("%d maps failed" % len(bad))


if __name__ == "__main__":
    main()
