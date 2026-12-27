# SPDX-License-Identifier: GPL-3.0-only
# Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
"""Draws the open wheel car of the IndyCar page for pack.py.

    python tools/race_art/open_wheel.py <render folder>

The car is our own, made here from plain shapes (no model, photo or logo):
a distance to the nearest surface, followed along each pixel's ray. Only
numpy is needed. It writes what stock_car.py writes: for the side and the
hero view the light without paint, then with the body white, then with the
trim white, and where the number goes.

x is forward, y to the left, z up, in metres from the ground under the middle
of the car.
"""
import argparse
import json
from pathlib import Path

import numpy as np

CARBON, BODY, TRIM, TYRE, RIM, HELMET, HUB, SIDEWALL = range(8)
# Each material's color (0 for paint, which has its own layer) and its gloss
LOOK = {
    CARBON: ((.030, .031, .036), .25), BODY: ((0, 0, 0), .55), TRIM: ((0, 0, 0), .55),
    TYRE: ((.022, .022, .024), .05), RIM: ((.50, .51, .54), .5), HELMET: ((.85, .85, .88), .6),
    HUB: ((.06, .06, .065), .2), SIDEWALL: ((.16, .16, .165), .05),
}
TALL = 1.15   # the panel's cars are a little taller than life, so a number fits
FRONT, REAR = 1.62, -1.48  # the axles

# The body's cross-sections, front to back: x, half the width, bottom, top
NOSE = np.array([(2.62, .05, .13, .19), (2.45, .10, .12, .26), (2.0, .14, .14, .37), (1.5, .19, .13, .49),
                 (1.0, .25, .08, .60), (.55, .32, .06, .66), (0, .35, .05, .66), (-.5, .34, .05, .66), (-.9, .25, .05, .5)])
COVER = np.array([(-.22, .12, .4, .96), (-.40, .15, .3, 1.02), (-.8, .16, .2, .98), (-1.2, .15, .2, .86),
                  (-1.7, .12, .25, .68), (-2.1, .06, .30, .50)])
PODS = np.array([(.55, .62, .14, .38), (.45, .74, .07, .50), (.1, .82, .05, .55), (-.5, .82, .05, .55),
                 (-.95, .66, .05, .50), (-1.4, .36, .06, .42), (-1.85, .18, .08, .34)])


def curved(s, n=60):
    """The sections joined by a curve in place of straight lines."""
    x = np.linspace(s[0, 0], s[-1, 0], n)
    t = np.column_stack([x] + [np.interp(-x, -s[:, 0], s[:, k]) for k in (1, 2, 3)])
    for _ in range(6):
        t[1:-1, 1:] = (t[:-2, 1:] + 2 * t[1:-1, 1:] + t[2:, 1:]) / 4
    return t


NOSE, COVER, PODS = curved(NOSE), curved(COVER), curved(PODS)


def loft(p, s, r):
    """A tube of rounded boxes through the sections s."""
    x, y, z = p
    at = [np.interp(-x, -s[:, 0], s[:, k]) for k in (1, 2, 3)]
    mid, half = (at[1] + at[2]) / 2, (at[2] - at[1]) / 2
    r = np.minimum(r, np.minimum(at[0], half) * .95)
    qx = np.abs(x - (s[0, 0] + s[-1, 0]) / 2) - (s[0, 0] - s[-1, 0]) / 2
    qy, qz = np.abs(y) - at[0] + r, np.abs(z - mid) - half + r
    d = np.hypot(np.maximum(qy, 0), np.maximum(qz, 0)) + np.minimum(np.maximum(qy, qz), 0) - r
    return np.hypot(np.maximum(d, 0), np.maximum(qx, 0)) + np.minimum(np.maximum(d, qx), 0)


def box(p, mid, half, r=.01):
    q = [np.abs(p[k] - mid[k]) - half[k] + r for k in range(3)]
    return (np.sqrt(sum(np.maximum(v, 0) ** 2 for v in q)) + np.minimum(np.maximum(np.maximum(q[0], q[1]), q[2]), 0) - r)


def rod(p, a, b, r):
    a, b = np.array(a, float), np.array(b, float)
    ab = b - a
    t = np.clip(sum((p[k] - a[k]) * ab[k] for k in range(3)) / (ab @ ab), 0, 1)
    return np.sqrt(sum((p[k] - a[k] - t * ab[k]) ** 2 for k in range(3))) - r


def disc(p, mid, radius, half, r):
    """A wheel shape, its axle along y."""
    a = np.hypot(p[0] - mid[0], p[2] - mid[2]) - radius + r
    b = np.abs(p[1] - mid[1]) - half + r
    return np.hypot(np.maximum(a, 0), np.maximum(b, 0)) + np.minimum(np.maximum(a, b), 0) - r


def smooth(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def shapes(p):
    """The distance to the car and the material there."""
    x, y, z = p
    s = (x, np.abs(y), z)  # the two sides are the same
    out = []
    shell = smooth(smooth(loft(p, NOSE, .12), loft(p, PODS, .13), .06), loft(p, COVER, .09), .08)
    # The nose's tip, a stripe down to the floor and the spine are the trim's
    trim = (x > 1.75) | (z < .15 + .03 * np.clip(x, -2, 1)) | ((z > .80) & (x < -.1))
    out.append((shell, np.where(trim, TRIM, BODY)))
    out.append((box(s, (-.35, 0, .035), (1.25, .86, .02)), CARBON))
    # The wings
    out.append((box(s, (2.42, .5, .13), (.17, .46, .022)), TRIM))
    out.append((box(s, (2.20, .60, .215), (.11, .34, .018)), TRIM))
    out.append((box(s, (2.34, .94, .18), (.31, .018, .13)), TRIM))
    out.append((box(s, (-2.14, 0, .90), (.19, .60, .03)), TRIM))
    out.append((box(s, (-2.30, 0, 1.0), (.09, .60, .025)), TRIM))
    out.append((box(s, (-2.12, .61, .79), (.33, .02, .26)), TRIM))
    out.append((box(s, (-2.05, .1, .62), (.10, .02, .28)), CARBON))
    out.append((box(s, (-2.10, 0, .28), (.32, .13, .09), .04), CARBON))
    # The driver, and the screen's frame round the cockpit
    out.append((np.sqrt((x + .02) ** 2 + (y / .9) ** 2 + (z - .82) ** 2) - .155, HELMET))
    out.append((rod(s, (.62, 0, .70), (.34, .20, .93), .026), CARBON))
    out.append((rod(s, (.34, .20, .93), (-.24, .30, .98), .028), CARBON))
    out.append((rod(s, (.80, 0, .60), (.42, 0, .92), .024), CARBON))
    # Wheels, brakes and arms
    for ax, r, half, w in ((FRONT, .345, .15, .80), (REAR, .37, .19, .78)):
        mid = (ax, w, r)
        tyre = disc(s, mid, r, half, .05)
        rad = np.hypot(x - ax, z - r)
        well = disc(s, (ax, w + half, r), r * .66, .05, .01)
        out.append((np.maximum(tyre, -well), np.where((rad < r * .86) & (rad > r * .74), SIDEWALL, TYRE)))
        ring = np.maximum(disc(s, (ax, w + half - .035, r), r * .67, .03, .01), -disc(s, (ax, w + half, r), r * .54, .2, .01))
        out.append((ring, RIM))
        turn = np.arctan2(z - r, x - ax) * 5 / (2 * np.pi)
        spoke = np.abs(turn - np.round(turn)) * 2 * np.pi / 5 * rad - .045
        out.append((np.maximum(disc(s, (ax, w + half - .05, r), r * .60, .025, .01), spoke), RIM))
        out.append((disc(s, (ax, w + half - .09, r), r * .6, .02, .01), HUB))
        for dx, z0, z1 in ((.22, .20, .24), (-.22, .20, .24), (.18, .42, .46), (-.18, .42, .46)):
            out.append((rod(s, (ax + dx, .12, z0), (ax, w - half, z1), .018), CARBON))
    d = np.stack([np.broadcast_to(a, x.shape) for a, _ in out])
    m = np.stack([np.broadcast_to(b, x.shape) for _, b in out])
    k = d.argmin(0)[None]
    return np.take_along_axis(d, k, 0)[0], np.take_along_axis(m, k, 0)[0]


def screen(p):
    """The clear screen round the cockpit."""
    s = np.array([(.86, .10, .5, .62), (.62, .22, .5, .74), (.34, .30, .5, .93), (0, .34, .5, .97), (-.26, .33, .5, .99)])
    return loft(p, s, .10)


def car(p):
    d, m = shapes((p[0], p[1], p[2] / TALL))
    return d * .72, m


def walk(at, way, far, solid):
    """How far along each ray the surface is, inf for never."""
    t = np.zeros(len(at))
    hit = np.full(len(at), np.inf)
    live = np.arange(len(at))
    for _ in range(140):
        q = at[live] + way[live] * t[live, None]
        d = solid(q.T)
        close = d < .0012
        hit[live[close]] = t[live[close]]
        t[live] += np.maximum(d, .001)
        live = live[~close & (t[live] < far)]
        if len(live) == 0:
            break
    return hit


def render(yaw, up, away, wide, aim):
    """The view from `away` metres off, yaw degrees round from the car's right
    side toward its nose, as light (h x w x 3), body and trim (h x w) and
    alpha, and a function from a point on the car to its pixel."""
    a, e = np.radians(yaw), np.radians(up)
    eye = np.array(aim) + away * np.array([np.sin(a) * np.cos(e), -np.cos(a) * np.cos(e), np.sin(e)])
    fwd = np.array(aim) - eye
    fwd /= np.linalg.norm(fwd)
    right = np.cross(fwd, (0, 0, 1))
    right /= np.linalg.norm(right)
    top = np.cross(right, fwd)
    w, h, reach = wide, wide * 5 // 12, 6.6
    k = reach / away / w
    v, u = np.mgrid[0:h, 0:w] + .5
    way = fwd + ((u - w / 2) * k)[..., None] * right + ((h / 2 - v) * k)[..., None] * top
    way = (way / np.linalg.norm(way, axis=-1, keepdims=True)).reshape(-1, 3)
    at = np.broadcast_to(eye, way.shape) + way * (away - 3.6)
    hit = walk(at, way, 7.5, lambda p: car(p)[0])
    on = np.isfinite(hit)
    p = at[on] + way[on] * hit[on, None]
    mat = car(p.T)[1]
    step = .004 * np.eye(3)
    n = np.stack([car((p + s).T)[0] - car((p - s).T)[0] for s in step], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True) + 1e-9
    sun = np.array([.42, -.55, .95])
    sun /= np.linalg.norm(sun)
    lit = ~np.isfinite(walk(p + n * .02, np.broadcast_to(sun, p.shape), 2.5, lambda q: car(q)[0]))
    open_ = np.ones(len(p))
    for r in (.05, .12, .25, .45):  # darker where something is near
        open_ -= np.clip(r - car((p + n * r).T)[0] / .72, 0, None) / r * .22
    open_ = np.clip(open_, .15, 1)
    light = open_ * (.34 + .30 * n[:, 2]) + 1.15 * lit * np.clip(n @ sun, 0, 1)
    light = np.maximum(light, .05)
    gloss = np.array([LOOK[i][1] for i in range(8)])[mat]
    half = sun - way[on]
    half /= np.linalg.norm(half, axis=-1, keepdims=True)
    back = way[on] - 2 * (way[on] * n).sum(-1, keepdims=True) * n
    rim = np.clip(1 + (way[on] * n).sum(-1), 0, 1) ** 4
    shine = gloss * (lit * .9 * np.clip((n * half).sum(-1), 0, 1) ** 60 + open_ * (.05 + .5 * rim) * np.clip(back[:, 2] + .15, 0, 1))
    rest = np.array([LOOK[i][0] for i in range(8)])[mat] * light[:, None] + shine[:, None]
    body, trim = light * .92 * (mat == BODY), light * .92 * (mat == TRIM)
    # Seen through the screen: darker, with the sky on it
    through = walk(at[on], way[on], 7.5, lambda q: screen((q[0], q[1], q[2] / TALL)) * .72) < hit[on] - .01
    rest[through] = rest[through] * .62 + np.array([.035, .045, .06])
    body, trim = np.where(through, body * .62, body), np.where(through, trim * .62, trim)
    out = np.zeros((h * w, 6))
    out[on] = np.column_stack([rest, body, trim, np.ones(on.sum())])
    # The ground under the car, dark near it
    t = -at[:, 2] / np.where(way[:, 2] < 0, way[:, 2], -1e-9)
    g = ~on & (t < 9)
    q = at[g] + way[g] * t[g, None]
    near = np.clip(1 - car((q + (0, 0, .02)).T)[0] / .72 / .30, 0, 1)
    out[g, 5] = near ** .7 * .86

    def pixel(point):
        d = (np.array(point) * (1, 1, TALL)) - eye
        z = d @ fwd
        return (d @ right) / z / k + w / 2, h / 2 - (d @ top) / z / k

    return out.reshape(h, w, 6), pixel


# The number goes on the pod and the cover behind the driver
VIEWS = {
    "side": dict(yaw=13, up=13, away=17, aim=(.12, 0, .52)),
    "hero": dict(yaw=30, up=8, away=9, aim=(.10, 0, .50)),
}
QUAD = {
    "side": [(-1.02, -.70, .66), (.10, -.78, .66), (.10, -.83, .12), (-1.02, -.70, .12)],
    "hero": [(-.80, -.78, .64), (.26, -.80, .64), (.26, -.83, .11), (-.80, -.78, .11)],
}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", type=Path)
    ap.add_argument("--wide", type=int, default=720)
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    info = {}
    for name, v in VIEWS.items():
        a, pixel = render(v["yaw"], v["up"], v["away"], args.wide, v["aim"])
        cols = np.where((a[..., 5] > .99).any(0))[0]
        x0, x1 = cols[0], cols[-1] + 1
        a = a[:, x0:x1]
        if name == "hero":
            # The page's big car ends three pixels past the screen's edge
            a = np.pad(a, ((0, 0), (0, a.shape[1] // 25), (0, 0)))
        rest = np.dstack([a[..., :3], a[..., 5]])
        np.save(args.out / f"{name}-rest.npy", rest.astype(np.float32))
        for k, p in ((3, "body"), (4, "trim")):
            np.save(args.out / f"{name}-{p}.npy", (rest + np.dstack([a[..., k]] * 3 + [a[..., 5] * 0])).astype(np.float32))
        quad = [pixel(q) for q in QUAD[name]]
        info[name] = {"size": [a.shape[1], a.shape[0]], "door": [[float(x - x0), float(y)] for x, y in quad]}
    (args.out / "info.json").write_text(json.dumps(info))


if __name__ == "__main__":
    main()
