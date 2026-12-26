"""Packs a racing series' car into components/gameday/<series>_car_art.h.

    python tools/race_art/pack.py nascar <render folder> [--sheet <picture.png>]

Reads what stock_car.py rendered and shrinks each view to the widths the
page draws (Series). A pixel becomes one byte, an entry in a table all the
sizes share. An entry holds the light that reaches the panel whatever the
paint is (glass, tires, the shine), how much of the body's color and how much
of the trim's to add to it, and how solid the pixel is. racing_cars.h paints
the table once a car, then draws it.

The digits on the car are our own, drawn here from strokes: 16 levels a
pixel, leaning as the door does.

--sheet draws what the panel will, from the packed bytes, for checking by eye.
"""
import argparse
import json
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parents[2] / "components" / "gameday"


@dataclass
class Series:
    name: str     # in the header's names
    what: str     # for its top comment
    entries: int  # in the table; 255 is a pixel with nothing there, so 255 at most
    sizes: tuple = (("side", 62), ("side", 56), ("side", 50), ("hero", 104), ("hero", 66))
    # CarArt's pictures, in its order: far, near, side64, hero, hero64
    art: tuple = ("Side56", "Side62", "Side50", "Hero104", "Hero66")
    # The sheet's cars: number, body, trim, ink
    looks: tuple = ()


SERIES = {
    "nascar": Series("Nascar", "The stock car on the NASCAR page and the digits on its door", 255),
    # Its far lane has the small car of a one module panel, which saves 1.2 KB
    "indycar": Series("Indycar", "The open wheel car on the IndyCar page and the digits on its side", 112,
                      (("side", 62), ("side", 50), ("hero", 104), ("hero", 66)),
                      ("Side50", "Side62", "Side50", "Hero104", "Hero66"),
                      looks=(("10", (255, 205, 0), (215, 20, 30), (24, 24, 28)), ("5", (24, 24, 28), (255, 125, 0), (255, 255, 255)),
                             ("12", (255, 50, 45), (230, 255, 50), (230, 255, 50)), ("9", (255, 110, 30), (10, 75, 180), (10, 75, 180)),
                             ("27", (20, 130, 240), (24, 24, 28), (255, 255, 255)), ("66", (190, 20, 40), (255, 255, 255), (255, 255, 255)),
                             ("3", (255, 255, 255), (230, 20, 30), (230, 20, 30)), ("20", (180, 220, 230), (255, 220, 30), (24, 24, 28)))),
}
RANGE = 6.0  # the brightest light an entry holds
SOLID = 0.12  # pixels fainter than this are left out

# Each digit's strokes in a 100 by 150 box
STROKE = 27
L, R, T, B, M, C = 14, 86, 14, 136, 75, 14
STROKES = {
    0: [[(L + C, T), (R - C, T), (R, T + C), (R, B - C), (R - C, B), (L + C, B), (L, B - C), (L, T + C), (L + C, T)]],
    1: [[(28, 38), (56, T), (56, B)]],
    2: [[(L, T + C + 8), (L + C, T), (R - C, T), (R, T + C), (R, M - 12), (L, B), (R, B)]],
    3: [[(L, T), (R - C, T), (R, T + C), (R, M - C), (R - C, M), (38, M)],
        [(R - C, M), (R, M + C), (R, B - C), (R - C, B), (L, B)]],
    4: [[(56, T), (L, 98), (R + 8, 98)], [(66, T), (66, B)]],
    5: [[(R, T), (L, T), (L, M - 10), (R - C, M - 10), (R, M + C - 10), (R, B - C), (R - C, B), (L, B)]],
    6: [[(R, T), (L + C, T), (L, T + C), (L, B - C), (L + C, B), (R - C, B), (R, B - C), (R, M + C - 6), (R - C, M - 6),
         (L, M - 6)]],
    7: [[(L, T), (R, T), (44, B)]],
    8: [[(L + C, T), (R - C, T), (R, T + C), (R, B - C), (R - C, B), (L + C, B), (L, B - C), (L, T + C), (L + C, T)],
        [(L, M), (R, M)]],
    9: [[(L, B), (R - C, B), (R, B - C), (R, T + C), (R - C, T), (L + C, T), (L, T + C), (L, M - C + 6), (L + C, M + 6),
         (R, M + 6)]],
}


def shrink(a, w):
    """An area average, w pixels wide."""
    h = round(a.shape[0] * w / a.shape[1])
    if a.ndim == 2:
        return np.asarray(Image.fromarray(a.astype(np.float32), "F").resize((w, h), Image.BOX))
    return np.dstack([shrink(a[..., c], w) for c in range(a.shape[2])])


def coded(v, top):
    """0..top as 0..255, finer where it is dark."""
    return np.sqrt(np.clip(v, 0, top) / top) * 255


def layers(src, view, w):
    """h x w x 6: the light without paint, body, trim and alpha, coded."""
    rest = shrink(np.load(src / f"{view}-rest.npy"), w)
    part = [np.clip(shrink(np.load(src / f"{view}-{p}.npy"), w) - rest, 0, None)[..., :3].mean(-1) for p in ("body", "trim")]
    a = np.clip(rest[..., 3], 0, 1)
    k = 1 / np.maximum(a, 1e-3)
    # The ground's shadow alone, kept to the dark of it under the car
    light = (rest[..., :3].max(-1) + part[0] + part[1]) * k
    a = np.where(light < .004, np.clip((a - .45) / .4, 0, 1) * .8, a)
    return np.dstack([coded(rest[..., :3] * k[..., None], RANGE), coded(part[0] * k, RANGE), coded(part[1] * k, RANGE), a * 255])


def table(px, size):
    """The entries that fit the pixels best (k-means), and each pixel's."""
    # Paint and light show; a step in a very bright pixel doesn't
    x = px * np.array([1, 1, 1, 1.4, 1.4, .8])
    rng = np.random.default_rng(1)
    c = x[rng.choice(len(x), size, replace=False)]
    for _ in range(60):
        near = ((x[:, None] - c[None]) ** 2).sum(-1).argmin(1)
        for i in range(size):
            m = near == i
            c[i] = x[m].mean(0) if m.any() else x[((x - c[near]) ** 2).sum(-1).argmax()]
    near = ((x[:, None] - c[None]) ** 2).sum(-1).argmin(1)
    return (c / np.array([1, 1, 1, 1.4, 1.4, .8])).round().astype(int).clip(0, 255), near


def warp(img, quad, size):
    """img onto the four corners of quad, in a picture of this size."""
    w, h = img.size
    a, b = [], []
    for (x, y), (u, v) in zip(quad, [(0, 0), (w, 0), (w, h), (0, h)]):
        a += [[x, y, 1, 0, 0, 0, -u * x, -u * y], [0, 0, 0, x, y, 1, -v * x, -v * y]]
        b += [u, v]
    return img.transform(size, Image.PERSPECTIVE, tuple(np.linalg.solve(np.array(a, float), np.array(b, float))), Image.BICUBIC)


def digits(door, tall, lift):
    """Ten masks in the middle of the door, and where one digit's top left
    goes and two digits' go."""
    d = np.array(door)
    mid = d.mean(0)
    along = ((d[1] - d[0]) + (d[2] - d[3])) / 2
    up = ((d[0] - d[3]) + (d[1] - d[2])) / 2
    up = up * tall / np.hypot(*up)
    mid = mid + up * lift
    # A digit is two thirds as wide as tall, and leans forward
    wide = along / np.hypot(*along) * tall * .74
    lean = along / np.hypot(*along) * tall * .10
    w, h = int(np.ceil(abs(wide[0]) + 2 * abs(lean[0]))), int(np.ceil(tall + abs(wide[1])))
    k = 16
    c = np.array([w / 2, h / 2])
    quad = [(c + s * wide / 2 + t * (up / 2 + lean)) * k for s, t in ((-1, 1), (1, 1), (1, -1), (-1, -1))]
    out = []
    for n in range(10):
        im = Image.new("L", (400, 600))
        g = ImageDraw.Draw(im)
        for line in STROKES[n]:
            p = [(x * 4, y * 4) for x, y in line]
            g.line(p, fill=255, width=int(STROKE * 4), joint="curve")
            for x, y in p:
                g.ellipse((x - STROKE * 2, y - STROKE * 2, x + STROKE * 2, y + STROKE * 2), fill=255)
        m = np.asarray(warp(im, quad, (w * k, h * k)).resize((w, h), Image.BOX), float)
        out.append((m / 17).round().astype(int).clip(0, 15))
    # Two digits stand a digit's width apart, along the door
    step = along / np.hypot(*along) * tall * .78
    at = [np.round(p - c).astype(int) for p in (mid, mid - step / 2, mid + step / 2)]
    return w, h, out, at


def paint(entry, body, trim):
    """What racing_cars.h does with an entry, for the sheet."""
    v = (entry[..., :5] / 255.0) ** 2 * RANGE
    lin = lambda c: (np.array(c) / 255.0) ** 2.2
    a = (v[..., :3] + v[..., 3:4] * lin(body) + v[..., 4:5] * lin(trim)) * .8
    y = (a * (.3, .5, .2)).sum(-1, keepdims=True)
    a = np.clip(y + (a - y) * 1.45, 0, None)
    return (np.clip(a / (1 + .18 * a), 0, 1) ** (1 / 2.2) * 255)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("series", choices=SERIES)
    ap.add_argument("src", type=Path)
    ap.add_argument("--sheet", type=Path)
    args = ap.parse_args()
    info = json.loads((args.src / "info.json").read_text())
    car = SERIES[args.series]
    k_ = "k" + car.name
    pics = []
    for view, w in car.sizes:
        a = layers(args.src, view, w)
        on = a[..., 5] > SOLID * 255
        rows = np.where(on.any(1))[0]
        pics.append((view, w, a[rows[0]:rows[-1] + 1], on[rows[0]:rows[-1] + 1], rows[0]))
    entries, near = table(np.concatenate([a[on] for _, _, a, on, _ in pics]), car.entries)
    h = ["// SPDX-License-Identifier: GPL-3.0-only",
         "// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.",
         f"// {car.what}, made by",
         "// tools/race_art/pack.py; do not edit. racing_cars.h draws them.",
         "#pragma once", "", '#include "race_art.h"', "", f"#if LEAGUE_{args.series.upper()}()", "",
         "namespace espn {", "",
         f"inline constexpr uint8_t {k_}CarTable[{car.entries}][6] = {{"]
    row = []
    for e in entries:
        row.append("{" + ",".join(str(int(v)) for v in e) + "}")
        if len(row) == 5:
            h.append("    " + ", ".join(row) + ",")
            row = []
    if row:
        h.append("    " + ", ".join(row) + ",")
    h += ["};", ""]
    total, start, sheet = car.entries * 6, 0, []
    for view, w, a, on, top in pics:
        idx = np.full(on.shape, 255)
        idx[on] = near[start:start + on.sum()]
        start += on.sum()
        name = f"{view.capitalize()}{w}"
        spans, px = [], []
        for y in range(len(on)):
            xs = np.where(on[y])[0]
            x0, x1 = xs[0], xs[-1] + 1
            spans.append(f"{{{x0},{x1 - x0}}}")
            px += [int(v) for v in idx[y, x0:x1]]
        k = w / info[view]["size"][0]
        door = [(x * k, y * k - top) for x, y in info[view]["door"]]
        side = np.hypot(door[0][0] - door[3][0], door[0][1] - door[3][1])
        dw, dh, masks, at = digits(door, side * (1.1 if view == "side" else 1.0), .04 if view == "side" else .03)
        packed = []
        for m in masks:
            for r in m:
                r = list(r) + [0] * (len(r) % 2)
                packed += [r[i] << 4 | r[i + 1] for i in range(0, len(r), 2)]
        def arr(kind, vals, per):
            h.append(f"inline constexpr uint8_t {k_}{kind}{name}[] = {{")
            for i in range(0, len(vals), per):
                h.append("    " + ",".join(str(v) for v in vals[i:i + per]) + ",")
            h.append("};")
        h.append(f"inline constexpr uint8_t {k_}Row{name}[][2] = {{{','.join(spans)}}};")
        arr("Px", px, 30)
        arr("Digit", packed, 30)
        h.append(f"inline constexpr CarSprite {k_}{name}{{{w}, {len(on)}, {k_}Row{name}, {k_}Px{name}, {dw}, {dh}, "
                 f"{k_}Digit{name}, {{{', '.join('{%d, %d}' % tuple(p) for p in at)}}}}};")
        h.append("")
        size = len(spans) * 2 + len(px) + len(packed)
        total += size
        print(f"{name}: {w}x{len(on)}, {size} bytes, digits {dw}x{dh}")
        sheet.append((idx, masks, at, dw, dh))
    h += [f"inline constexpr CarArt {k_}Car{{{k_}CarTable, {car.entries}, {', '.join(f'&{k_}{a}' for a in car.art)}}};", "",
          "}  // namespace espn", "", f"#endif  // LEAGUE_{args.series.upper()}()", ""]
    (OUT / f"{args.series}_car_art.h").write_text("\n".join(h), encoding="utf-8", newline="\n")
    print(f"{total} bytes in all")
    if args.sheet:
        looks = car.looks or [("5", (235, 235, 235), (20, 60, 190), (200, 20, 30)), ("17", (12, 70, 215), (235, 235, 235), (255, 255, 255)),
                 ("24", (190, 12, 18), (20, 50, 170), (255, 220, 40)), ("22", (255, 205, 0), (205, 15, 15), (15, 15, 15)),
                 ("45", (200, 10, 22), (235, 235, 235), (255, 255, 255)), ("8", (24, 24, 28), (200, 10, 22), (255, 255, 255)),
                 ("60", (225, 225, 225), (0, 90, 60), (0, 80, 50)), ("93", (20, 150, 60), (24, 24, 28), (255, 255, 255))]
        full = np.zeros((256, 6), int)
        full[:car.entries] = entries
        big = Image.new("RGB", (112 * len(looks), 170), (70, 73, 80))
        y = 4
        for idx, masks, at, dw, dh in sheet:
            for i, (num, body, trim, ink) in enumerate(looks):
                e = full[idx]
                rgb, other = paint(e, body, trim), paint(e, ink, ink)
                for n, ch in enumerate(num):
                    x0, y0 = at[0 if len(num) == 1 else n + 1]
                    m = masks[int(ch)][:, :, None] / 15
                    rgb[y0:y0 + dh, x0:x0 + dw] = rgb[y0:y0 + dh, x0:x0 + dw] * (1 - m) + other[y0:y0 + dh, x0:x0 + dw] * m
                a = e[..., 5:] / 255
                bg = np.full(rgb.shape, 72.0)
                big.paste(Image.fromarray((rgb * a + bg * (1 - a)).astype(np.uint8)), (i * 112 + 4, y))
            y += idx.shape[0] + 6
        big.resize((big.width * 3, big.height * 3), Image.NEAREST).save(args.sheet)


if __name__ == "__main__":
    main()
