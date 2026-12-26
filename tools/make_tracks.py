#!/usr/bin/env python3
"""Draws the tracks, and works out their walls and racing lines: tracks/built/trackN.bin.

  make_tracks.py            all of them, side by side
  make_tracks.py 4 6        some
  make_tracks.py --png DIR  pictures too: the track as drawn, and its racing line

tools/track_specs.py says what each is: a shape and a theme. Needs numpy and Pillow (the project's .venv). The
results are committed, so the build needs neither.

A track is 512 x 384 pixels, in 8 x 8 tiles of 256 colours. An edge that curves makes a lot of different tiles: up to
256 go in the set of plane 0, the rest in plane 1's. If there are too many, the likest are merged.
What the cars drive under is on plane 2, in tiles of 16 colours. trackN.bin is track_xram_t (src/xram.h), then
track_ram_t (src/track.h).
"""

import argparse
import math
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import racing_line as rl  # noqa: E402
import scenery  # noqa: E402
from track_specs import THEMES, TRACKS  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
W, H = 512, 384
SET_A, SET_B, SET_O = 256, 224, 160      # as in src/xram.h
PATH_MAX = 250
BARRIER = 6                              # px thick
# What a pixel shows, and the price of showing something else there when tiles are merged
GROUND, ROAD, LINE, WALL = range(4)
MISSING = (0, 2000, 8000, 40000)
YY, XX = np.mgrid[0:H, 0:W].astype(float)


# --------------------------------------------------------------------------- shapes

def blur(a, sigma):
    r = int(sigma * 3) + 1
    k = np.exp(-np.arange(-r, r + 1) ** 2 / (2 * sigma ** 2))
    k /= k.sum()
    a = np.apply_along_axis(lambda v: np.convolve(np.pad(v, r, mode="edge"), k, "valid"), 0, a)
    return np.apply_along_axis(lambda v: np.convolve(np.pad(v, r, mode="edge"), k, "valid"), 1, a)


def spline(pts, closed=True, step=2.0):
    """A centripetal-ish Catmull-Rom curve through the points, as points about step apart"""
    p = np.array(pts, float)
    n, out = len(p), []
    for i in range(n if closed else n - 1):
        a, b, c, d = (p[(i + k) % n] if closed else p[min(max(i + k, 0), n - 1)] for k in (-1, 0, 1, 2))
        m = max(2, int(np.linalg.norm(c - b) / step))
        t = np.linspace(0, 1, m, endpoint=False)[:, None]
        out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
    if not closed:
        out.append(p[-1:])
    return np.concatenate(out)


def near(pts):
    """Distance from each pixel to a line of closely spaced points"""
    best = np.full((H, W), 1e9)
    for i in range(0, len(pts), 32):
        q = pts[i:i + 32]
        d = (XX[..., None] - q[:, 0]) ** 2 + (YY[..., None] - q[:, 1]) ** 2
        best = np.minimum(best, d.min(-1))
    return np.sqrt(best)


def shape(spec):
    """(px inside the road's edge, px inside the barrier, a guide line for the racing line)"""
    if "layout" in spec:
        from trackdata import Track
        t = Track(ROOT / "tracks" / spec["layout"])
        import json
        guide = np.array(json.loads((t.folder / "waypoints.json").read_text()), float)
        # The road is what can be reached from the start, not through a diagonal gap: so with the walls 3 px thicker
        free, seen = rl.distance_field(t.walls()) > 3, np.zeros((H, W), bool)
        stack = [(int(guide[0][1]), int(guide[0][0]))]
        while stack:
            y, x = stack.pop()
            if 0 <= y < H and 0 <= x < W and free[y, x] and not seen[y, x]:
                seen[y, x] = True
                stack += [(y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)]
        seen = (rl.distance_field(seen) <= 3) & ~t.walls()
        road = blur(rl.distance_field(~seen) - rl.distance_field(seen), 5)
    else:
        guide = spline(spec["line"])
        road = spec.get("width", 54) / 2 - near(guide)
    if "gate" in spec:
        lane = spline(spec["gate"]["lane"], closed=False)
        road = np.maximum(road, spec["gate"].get("width", 30) / 2 - near(lane))
    out = road + spec.get("verge", 0)
    for x, y, r in spec.get("runoff", ()):
        out = np.maximum(out, r - np.hypot(XX - x, YY - y))
    if spec.get("runoff"):
        out = np.maximum(blur(out, 3), road)
    return road, out, guide


def contours(inside):
    """The outline of a mask: loops of points, with the inside on one side"""
    m = np.pad(inside, 1)
    go = {}
    ys, xs = np.nonzero(m)
    for y, x in zip(ys, xs):
        if not m[y - 1, x]: go.setdefault((x, y), []).append((x + 1, y))
        if not m[y, x + 1]: go.setdefault((x + 1, y), []).append((x + 1, y + 1))
        if not m[y + 1, x]: go.setdefault((x + 1, y + 1), []).append((x, y + 1))
        if not m[y, x - 1]: go.setdefault((x, y + 1), []).append((x, y))
    loops = []
    while go:
        at = start = next(iter(go))
        loop = []
        while at in go:
            loop.append(at)
            nxt = go[at].pop()
            if not go[at]:
                del go[at]
            at = nxt
            if at == start:
                break
        if len(loop) > 40:
            p, k = np.array(loop, float) - 1, np.hanning(17)
            k /= k.sum()
            p = np.stack([np.convolve(np.concatenate([p[-8:, i], p[:, i], p[:8, i]]), k, "valid") for i in (0, 1)], 1)
            loops.append(p)
    return loops


def along(loops, period):
    """For each pixel near an outline: how far along it is, as a share of the period, and how much it bends there"""
    pts, dist, bend = [], [], []
    for p in loops:
        seg = np.linalg.norm(np.diff(np.vstack([p, p[:1]]), axis=0), axis=1)
        total = seg.sum()
        s = np.concatenate([[0], np.cumsum(seg)[:-1]])
        s *= max(1, round(total / period)) / total                     # a whole number of periods, all the way round
        a, b = p - np.roll(p, 14, 0), np.roll(p, -14, 0) - p
        turn = np.abs(np.angle(np.exp(1j * (np.arctan2(b[:, 1], b[:, 0]) - np.arctan2(a[:, 1], a[:, 0])))))
        k = np.hanning(49)
        turn = np.convolve(np.concatenate([turn[-24:], turn, turn[:24]]), k / k.sum(), "valid") if len(turn) > 48 else turn
        pts.append(p); dist.append(s); bend.append(turn)
    pts, dist, bend = np.concatenate(pts), np.concatenate(dist), np.concatenate(bend)
    return pts, dist, bend


# --------------------------------------------------------------------------- painting

def texture(seed, colour, amount, coarse=0.0):
    """16 x 16, repeating, so it makes only four tiles"""
    r = np.random.default_rng(seed)
    n = r.normal(0, 1, (16, 16))
    big = r.normal(0, 1, (4, 4)).repeat(4, 0).repeat(4, 1)
    n = (n * (1 - coarse) + big * coarse) * amount
    t = np.clip(np.array(colour, float) + n[..., None], 0, 255)
    return np.tile(t, (H // 16, W // 16, 1))


def mix(img, mask, colour, a=1.0):
    m = (np.clip(mask, 0, 1) * a)[..., None]
    img[:] = img * (1 - m) + np.asarray(colour, float) * m


def band(d, a, b):
    """1 for a <= d < b, with soft edges"""
    return np.clip(d - a + 0.5, 0, 1) * np.clip(b - d + 0.5, 0, 1)


def shifted(mask, dx, dy):
    out = np.zeros_like(mask)
    out[dy:, dx:] = mask[:H - dy, :W - dx]
    return out


def paint(n, spec, theme, road, out, path):
    ground = texture(n, theme["ground"], theme.get("grain", 5), 0.3)
    stripes = theme.get("stripes")
    if stripes:                                # as mown
        mix(ground, ((XX // 8 + YY // 8) % 2 == 0).astype(float), stripes, 0.5)
    tar = texture(n + 50, theme["road"], theme.get("road_grain", 5), 0.0)
    verge = texture(n + 80, theme.get("verge", theme["ground"]), theme.get("grain", 5) + 2, 0.4)

    img = ground.copy()
    scenery.on_the_ground(img, spec, theme, out)                # shadows of trees
    mix(img, out + 0.5, verge)
    mix(img, road + 0.5, tar)

    # the white line, and the kerbs where it bends
    pts, s, bend = along(contours(road > 0), 12)
    edge = np.argwhere((road > -1) & (road < 6))
    q = edge[:, ::-1] + 0.5
    idx = np.concatenate([((q[i:i + 400, None] - pts[None]) ** 2).sum(-1).argmin(1) for i in range(0, len(q), 400)])
    phase, curve = np.zeros((H, W)), np.zeros((H, W))
    phase[edge[:, 0], edge[:, 1]], curve[edge[:, 0], edge[:, 1]] = s[idx] % 1, bend[idx]
    mix(img, band(road, 4.5, 5.6), theme["line"], 0.75)
    kerb = band(road, -0.5, 4) * (curve > 0.20)
    mix(img, kerb * (phase < 0.5), theme["kerb"][0])
    mix(img, kerb * (phase >= 0.5), theme["kerb"][1])
    mix(img, band(road, 3.4, 4.2) * (curve > 0.20), (20, 20, 24), 0.7)

    kinds = np.where(road > 0, ROAD, GROUND)
    kinds[(band(road, 4.5, 5.6) > 0.4) | (kerb > 0.4)] = LINE

    # the start: squares across the road
    x0, y0, h0 = path["x"][0], path["y"][0], round(path["h"][0] / 64) * math.pi / 2        # squarely across
    fx, fy = -math.sin(h0), -math.cos(h0)
    u, v = (XX + 0.5 - x0) * fx + (YY + 0.5 - y0) * fy, (XX + 0.5 - x0) * -fy + (YY + 0.5 - y0) * fx
    here = (np.abs(v) < 60) & (road > 0) & (np.hypot(XX - x0, YY - y0) < 60)
    line = here & (u >= -6) & (u < 6)
    mix(img, line.astype(float), (236, 236, 236))
    mix(img, (line & ((np.floor(u / 4) + np.floor(v / 4)) % 2 == 0)).astype(float), (24, 24, 28))
    for slot in range(4):                       # the grid's boxes, as race_setup() places the cars
        back, side = 24 + 24 * (slot >> 1), 10 if slot & 1 else -10
        box = (np.abs(v - side) < 7) & (u > -back - 10) & (u < -back + 11)
        core = (np.abs(v - side) < 6) & (u < -back + 10)
        mix(img, (box & ~core & here).astype(float) if back < 60 else (box & ~core & (road > 0)).astype(float), theme["line"], 0.8)

        kinds[box & ~core & (road > 0)] = LINE
    kinds[line] = LINE

    # the boost pads: chevrons that point the way
    for i, lane in path["pads"]:
        h = path["h"][i] * 2 * math.pi / 256
        fx, fy = -math.sin(h), -math.cos(h)
        cx, cy = path["x"][i] - fy * lane, path["y"][i] + fx * lane
        a, b = (XX + 0.5 - cx) * fx + (YY + 0.5 - cy) * fy, (XX + 0.5 - cx) * -fy + (YY + 0.5 - cy) * fx
        pad = (np.abs(a) < 12) & (np.abs(b) < 9)
        mix(img, pad.astype(float), (28, 32, 60))
        wave = ((a + np.abs(b) * 0.8 + 40) % 8) < 4
        mix(img, (pad & wave & (np.abs(b) < 8)).astype(float), theme.get("pad", (60, 220, 255)))
        mix(img, (pad & (np.abs(b) >= 8)).astype(float), (240, 240, 255))
        kinds[pad] = LINE

    # the barrier: blocks of two colours, lit from the top left, and its shadow
    d = -out
    wall = band(d, 0, BARRIER)
    mix(img, np.clip(shifted(wall, 3, 4) - wall, 0, 1), theme.get("shade", (0, 0, 0)), 0.45)
    pts, s, bend = along(contours(out > 0), 24)
    edge = np.argwhere((d > -1.5) & (d < BARRIER + 1.5))
    q = edge[:, ::-1] + 0.5
    idx = np.concatenate([((q[i:i + 400, None] - pts[None]) ** 2).sum(-1).argmin(1) for i in range(0, len(q), 400)])
    ey, ex = edge[:, 0], edge[:, 1]
    gy, gx = np.gradient(blur(d, 1.0))
    face = -(gx * 0.6 + gy * 0.8)[ey, ex]
    depth = d[ey, ex]
    c = np.where((s[idx] % 1 < 0.5)[:, None], *[np.array([theme["barrier"][k]], float) for k in (0, 1)])
    ridge = 1 - np.abs(depth - BARRIER / 2) / (BARRIER / 2)
    light = 1 + face * np.where(depth < BARRIER / 2, -0.38, 0.38) + 0.12 * ridge
    c = np.clip(c * light[:, None] + np.where(ridge > 0.72, 26, 0)[:, None], 0, 255)
    a = wall[ey, ex][:, None]
    img[ey, ex] = img[ey, ex] * (1 - a) + c * a
    rim = np.clip(band(d, BARRIER - 0.6, BARRIER + 0.6) + band(d, -0.6, 0.4) * 0.6, 0, 1)
    mix(img, rim, theme.get("rim", (18, 18, 26)), 0.8)
    kinds[(d > -0.5) & (d < BARRIER + 0.5)] = WALL
    return np.clip(img, 0, 255), kinds


# --------------------------------------------------------------------------- tiles

def rgb555(img):
    q = (np.clip(img, 0, 255).astype(int) * 31 + 127) // 255
    return q[..., 0] | q[..., 1] << 6 | q[..., 2] << 11 | 0x20


def unrgb(c):
    c = np.asarray(c).astype(int)
    return np.stack([c & 31, c >> 6 & 31, c >> 11 & 31], -1) * 255 // 31


def tiles_of(a):
    h, w = a.shape[0] // 8, a.shape[1] // 8
    return a.reshape(h, 8, w, 8, *a.shape[2:]).swapaxes(1, 2).reshape(h * w, 8, 8, *a.shape[2:])


def merge(tiles, limit, kinds):
    """At most limit different tiles: (the tiles, which for each cell, how many it had, the most pixels of
    barrier that a cell has wrong). The rest are drawn as the likest that's left. kinds: what each pixel shows, from paint()"""
    flat = tiles.reshape(len(tiles), -1)
    uniq, first, which, count = np.unique(flat, axis=0, return_index=True, return_inverse=True, return_counts=True)
    which = which.ravel()
    had, torn = len(uniq), 0
    if had > limit:
        # By colour alone, a white block of the barrier is much like snow. So a pixel that shows another thing costs
        # more than one that's only another colour: a hole in the barrier most, then in a line, and grass least.
        k = kinds.reshape(len(tiles), -1)[first]
        f = unrgb(uniq).reshape(had, -1).astype(np.float32)
        d = (f ** 2).sum(1)[:, None] + (f ** 2).sum(1)[None] - 2 * f @ f.T
        for kind, price in enumerate(MISSING):
            m = (k == kind).astype(np.float32)
            d += price * (m.sum(1)[:, None] + m.sum(1)[None] - 2 * m @ m.T)
        d = np.maximum(d, 0)
        np.fill_diagonal(d, 0)
        # Drop the one that's missed least, until they fit; then see if another would stand for its lot better.
        cost, kept = d * count[:, None], np.ones(had, bool)        # cost[a, b]: a's cells drawn as b
        near2 = np.argsort(cost, 1)[:, :2]
        everyone = np.arange(had)
        while kept.sum() > limit:
            best, nxt = near2.T
            loss = np.bincount(best, cost[everyone, nxt] - cost[everyone, best], had)
            loss[~kept] = np.inf
            out = int(loss.argmin())
            kept[out] = False
            cost[:, out] = np.inf
            redo = np.nonzero((near2 == out).any(1))[0]
            near2[redo] = np.argsort(cost[redo], 1)[:, :2]
        keep = np.nonzero(kept)[0]
        for _ in range(20):
            own = d[:, keep].argmin(1)
            new = [np.nonzero(own == i)[0] for i in range(len(keep))]
            new = np.array([g[(d[g][:, g] * count[g][:, None]).sum(0).argmin()] for g in new])
            if (new == keep).all():
                break
            keep = new
        keep = np.sort(keep)
        to = d[:, keep].argmin(1)
        torn = int(((k == WALL) != (k[keep[to]] == WALL)).sum(1).max())
        uniq, which = uniq[keep], to[which]
    return uniq.reshape(-1, 8, 8), which, had, torn


def quantise(img, colours):
    """The picture in at most that many of the VGA's colours"""
    c = rgb555(img)
    if len(np.unique(c)) <= colours:
        return c
    pic = Image.fromarray(unrgb(c).astype(np.uint8))
    pal = pic.quantize(colours, method=Image.Quantize.MEDIANCUT, kmeans=2)
    return rgb555(np.array(pal.convert("RGB")))


def reach(path, gate):
    """For each cell, how often something lying on the road may be over it. That's drawn between the planes, so
    it would be hidden by a tile of plane 1's."""
    n = np.zeros((H // 8, W // 8))
    for x, y, h, l, r in zip(path["x"], path["y"], path["h"], path["l"], path["r"]):
        a = h * math.pi / 128
        for lane in range(-l, r + 1, 2):
            cx, cy = x + lane * math.cos(a), y - lane * math.sin(a)
            n[int(cy - 8) // 8:int(cy + 7) // 8 + 1, int(cx - 8) // 8:int(cx + 7) // 8 + 1] += 1
    if gate:
        x, y, w, h = gate["rect"]
        n[y // 8:(y + h - 1) // 8 + 1, x // 8:(x + w - 1) // 8 + 1] += 1e6
    return n.ravel()


def pack(img, over, lain_on, kinds):
    """track_xram_t, and a note of how it went. lain_on: from reach()"""
    c = quantise(img, 255)
    tiles, which, had, torn = merge(tiles_of(c), SET_A + SET_B - 1, tiles_of(kinds))
    colours = np.unique(tiles)
    pal = np.zeros(256, int)
    pal[1:len(colours) + 1] = colours
    idx = (np.searchsorted(colours, tiles) + 1).astype(np.uint8)
    # In plane 0's set, those that things lie on, then the commonest. The game puts nothing where plane 1 would hide it.
    order = np.lexsort((-np.bincount(which, minlength=len(tiles)), -np.bincount(which, lain_on, len(tiles))))
    rank = np.argsort(order)
    tiles, idx, which = tiles[order], idx[order], rank[which]
    a = np.zeros((SET_A, 8, 8), np.uint8)
    b = np.zeros((SET_B, 8, 8), np.uint8)
    a[:min(SET_A, len(idx))] = idx[:SET_A]
    b[1:1 + max(0, len(idx) - SET_A)] = idx[SET_A:]
    map_a = np.where(which < SET_A, which, 0).astype(np.uint8)
    map_b = np.where(which < SET_A, 0, which - SET_A + 1).astype(np.uint8)

    # plane 2: 15 colours and none
    rgba = np.asarray(over)
    solid = rgba[..., 3] > 127
    oc = quantise(np.where(solid[..., None], rgba[..., :3], 0), 15)
    ocol = np.unique(oc[solid]) if solid.any() else np.array([0x20])
    ocol = ocol[:15]
    o = np.where(solid, np.searchsorted(ocol, oc).clip(0, 14) + 1, 0)
    opal = np.zeros(16, int)
    opal[1:len(ocol) + 1] = ocol
    ot = tiles_of(o)
    ou, ow = np.unique(ot.reshape(len(ot), -1), axis=0, return_inverse=True)
    if len(ou) > SET_O:
        sys.exit(f"{len(ou)} tiles of scenery to drive under; {SET_O} at most")
    os = np.zeros((SET_O, 64), np.uint8)
    os[:len(ou)] = ou                          # all clear sorts first
    packed = (os[:, ::2] << 4 | os[:, 1::2]).astype(np.uint8)
    blob = (struct.pack("<256H", *pal) + struct.pack("<16H", *opal) + map_a.tobytes() + map_b.tobytes()
            + ow.ravel().astype(np.uint8).tobytes() + a.tobytes() + b.tobytes() + packed.tobytes())
    note = f"{had} tiles{'' if had <= SET_A + SET_B - 1 else f' merged to {len(tiles)}, barrier torn by {torn} px of 64 at most'}, {len(colours)} colours, {len(ou)} over"
    shown = unrgb(tiles)[which.reshape(H // 8, W // 8)].swapaxes(1, 2).reshape(H, W, 3).astype(np.uint8)
    return blob, note, shown


def minimap(road):
    """64 x 48 of 2 bits: the road's shape, light in a dark rim"""
    m = (road > 2).reshape(48, 8, 64, 8).mean((1, 3)) > 0.5
    p = np.pad(m, 1)
    rim = (p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | p[1:-1, 2:]) & ~m
    v = (m * 2 + rim).astype(np.uint8)
    return (v[:, ::4] << 6 | v[:, 1::4] << 4 | v[:, 2::4] << 2 | v[:, 3::4]).astype(np.uint8).tobytes()


# --------------------------------------------------------------------------- one track

def build(n, png=None):
    spec = TRACKS[n - 1]
    theme = THEMES[spec["theme"]]
    road, out, guide = shape(spec)
    # Cars hit the barrier a pixel in, so that they seem to touch it
    cells = (out < 0.5).reshape(H // 2, 2, W // 2, 2).any(axis=(1, 3))
    walls = cells.repeat(2, 0).repeat(2, 1)
    gate = spec.get("gate")
    lane_shut = walls | (road < -1)
    if gate:
        x, y, w, h = gate["rect"]
        if any(v % 2 for v in gate["rect"]) or x % 16:
            sys.exit(f"track {n}: the gate's rect must be even, and its x a multiple of 16")
        lane_shut[y:y + h, x:x + w] = True
        lane = spline(gate["lane"], closed=False)
        lane_shut |= (near(lane) < gate.get("width", 30) / 2) & (spec.get("width", 54) / 2 - near(guide) < 0)
    path = rl.racing_line(guide, lane_shut, spec)
    path["pads"] = [(int(f * path["n"]) % path["n"], lane) for f, lane in spec.get("pads", ())]
    img, kinds = paint(n, spec, theme, road, out, path)
    over = scenery.overhead(img, spec, theme, road, out, path)
    blob, note, shown = pack(img, over, reach(path, gate), kinds)

    grass = ((road < 0) & (out > 0)).reshape(48, 8, 64, 8).mean((1, 3)) > 0.5
    ram = np.packbits(cells, axis=1).tobytes() + np.packbits(grass, axis=1).tobytes()
    P = path["n"]
    pad = lambda v, t: struct.pack(f"<{PATH_MAX}{t}", *[int(a) for a in v], *[0] * (PATH_MAX - P))
    ram += pad(path["x"], "h") + pad(path["y"], "h") + pad(path["h"], "B") + pad(path["l"], "B") + pad(path["r"], "B") + pad(path["v"], "B")
    # track_info_t
    pads = (path["pads"] + [(255, 0)] * 4)[:4]
    if gate:
        near_pt = lambda p: int(np.argmin(np.hypot(path["x"] - p[0], path["y"] - p[1])))
        g = (*gate["rect"], near_pt(gate["lane"][0]), near_pt(gate["lane"][-1]), gate.get("open", 200) // 2, gate.get("shut", 360) // 2)
        if g[5] <= g[4]:
            sys.exit(f"track {n}: the gate's lane must go forward ({g[4]} to {g[5]})")
    else:
        g = (0, 0, 0, 0, 0, 0, 0, 0)
    ram += struct.pack("<B", P) + b"".join(struct.pack("<Bb", *p) for p in pads)
    ram += struct.pack("<4H4B", *g)
    ram += struct.pack("<5B", theme.get("grip", 72), spec.get("oil", 2), spec.get("tornado", 0), spec.get("laps", 5), 0)
    ram += spec["name"].encode().ljust(16, b"\0")
    ram += minimap(road)
    (ROOT / "tracks" / "built").mkdir(exist_ok=True)
    (ROOT / "tracks" / "built" / f"track{n}.bin").write_bytes(blob + ram)

    if png:
        o = np.asarray(over)
        a = (o[..., 3:] > 127)
        Image.fromarray(np.where(a, o[..., :3], shown).astype(np.uint8)).save(Path(png) / f"track{n}.png")
        im = Image.fromarray((shown * 0.6).astype(np.uint8)).resize((W * 2, H * 2), 0)
        d = ImageDraw.Draw(im)
        for i in range(P):
            x, y, h = path["x"][i], path["y"][i], path["h"][i] * math.pi / 128
            rx, ry = math.cos(h), -math.sin(h)
            d.line([(2 * (x - rx * path["l"][i]), 2 * (y - ry * path["l"][i])), (2 * (x + rx * path["r"][i]), 2 * (y + ry * path["r"][i]))], fill=(80, 80, 200))
        for i in range(P):
            j, t = (i + 1) % P, min(1, path["v"][i] / 190)
            d.line([(2 * path["x"][i], 2 * path["y"][i]), (2 * path["x"][j], 2 * path["y"][j])], fill=(int(255 * (1 - t)), int(255 * t), 0), width=3)
            if i % 10 == 0:
                d.text((2 * path["x"][i], 2 * path["y"][i]), str(i), fill=(255, 255, 255))
        im.save(Path(png) / f"line{n}.png")
    return f"track {n} {spec['name']}: {note}; {P} points, slowest {path['v'].min() / 64:.2f} px a frame, least room {min(path['l'].min(), path['r'].min())}"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tracks", nargs="*", type=int)
    ap.add_argument("--png")
    a = ap.parse_args()
    if a.png:
        Path(a.png).mkdir(parents=True, exist_ok=True)
    which = a.tracks or range(1, len(TRACKS) + 1)
    with ProcessPoolExecutor(4) as pool:
        for line in pool.map(build, which, [a.png] * len(which)):
            print(line, flush=True)


if __name__ == "__main__":
    main()
