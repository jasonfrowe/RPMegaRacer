#!/usr/bin/env python3
"""Draws the sprites and the title: images/sprites.bin (sprites_t in src/xram.h), images/cars.bin (car_img) and
images/title.bin (the title's scenery: a palette, a map and tiles for plane 2). Needs numpy and Pillow.

  gen_sprites.py [--png FILE]   and a picture of it all

src/gen/sprites.h has the offsets. Everything is drawn four times the size, then sampled."""

import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
S = 4


class Pic:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.im = Image.new("RGBA", (w * S, h * S))
        self.d = ImageDraw.Draw(self.im)

    def disc(self, x, y, r, c, ry=None):
        ry = r if ry is None else ry
        self.d.ellipse([(x - r) * S, (y - ry) * S, (x + r) * S, (y + ry) * S], fill=c)
        return self

    def poly(self, pts, c):
        self.d.polygon([(x * S, y * S) for x, y in pts], fill=c)
        return self

    def rect(self, x0, y0, x1, y1, c):
        self.d.rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], fill=c)
        return self

    def line(self, x0, y0, x1, y1, w, c):
        self.d.line([(x0 * S, y0 * S), (x1 * S, y1 * S)], fill=c, width=round(w * S))
        return self

    def done(self):
        a = np.asarray(self.im)[S // 2::S, S // 2::S].copy()
        a[..., 3] = np.where(a[..., 3] > 127, 255, 0)
        return a


def rgb555(c):
    q = (np.asarray(c, int)[..., :3] * 31 + 127) // 255
    return q[..., 0] | q[..., 1] << 6 | q[..., 2] << 11 | 0x20


def outline(a, c=(16, 16, 24)):
    s = np.pad(a[..., 3] > 0, 1)
    rim = (s[:-2, 1:-1] | s[2:, 1:-1] | s[1:-1, :-2] | s[1:-1, 2:]) & ~s[1:-1, 1:-1]
    a[rim] = (*c, 255)
    return a


# ------------------------------------------------------------------- the cars: 16 x 16, nose up

CAR = """
................
.....tWWWWt.....
....WWWBBWWW....
......wBBw......
...KK.wBBw.KK...
...KK.bBBb.KK...
...KKkbBBbkKK...
......bBBb......
.....bbHHbb.....
.....bBHhBb.....
.....bBBBBb.....
...KKbBBBBbKK...
...KKbdBBdbKK...
...KK.dBBd.KK...
....WWWWWWWW....
....ddddddddd...
""".strip().split("\n")


def car(body, dark, light, trim, helmet):
    k = dict(B=body, b=light, d=dark, W=trim, w=tuple(v * 3 // 4 for v in trim), H=helmet, h=(30, 30, 40), K=(22, 22, 28), k=(90, 90, 104), t=dark)
    a = np.zeros((16, 16, 4), np.uint8)
    for y, row in enumerate(CAR):
        for x, c in enumerate(row[:16]):
            if c != ".":
                a[y, x] = (*k[c], 255)
    a[15, 12] = 0
    return a


CARS = [car((226, 34, 34), (140, 16, 28), (255, 96, 84), (250, 246, 236), (255, 226, 60)),
        car((40, 116, 240), (22, 60, 160), (110, 180, 255), (240, 246, 255), (255, 255, 255)),
        car((250, 190, 30), (190, 110, 16), (255, 232, 110), (40, 40, 52), (220, 40, 40)),
        car((60, 190, 80), (24, 110, 60), (146, 240, 130), (250, 250, 240), (60, 60, 200))]
SHADOW = np.zeros((16, 16, 4), np.uint8)
SHADOW[CARS[0][..., 3] > 0] = (18, 16, 26, 255)


# ------------------------------------------------------------------- pickups and slicks

def oil():
    p = Pic(24, 16)
    for x, y, r, ry in ((11, 8, 9, 5.5), (17, 9, 5.5, 4), (6, 10, 4.5, 3.5), (13, 4.6, 5, 3)):
        p.disc(x, y, r, (14, 12, 24), ry)
    p.disc(9, 7, 4, (52, 34, 92), 2).disc(9.5, 7.4, 2.6, (30, 92, 120), 1.1).disc(16.5, 9, 2.4, (92, 40, 96), 1.1)
    return p.done()


def wrench(turn):
    p = Pic(16, 16)
    a = math.pi / 4 + math.sin(turn * math.pi / 2) * 0.35
    c, s = math.cos(a), math.sin(a)
    at = lambda u, v: (8 + u * c - v * s, 8 + u * s + v * c)
    p.line(*at(-5, 0), *at(5, 0), 3, (150, 164, 190))
    p.line(*at(-5, -0.7), *at(5, -0.7), 1, (236, 242, 255))
    for e in (-1, 1):
        x, y = at(e * 5, 0)
        p.disc(x, y, 3, (176, 190, 214))
        p.poly([at(e * 5, -1.1), at(e * 9, -1.1), at(e * 9, 1.1), at(e * 5, 1.1)], (0, 0, 0, 0))
    return outline(p.done())


def coin(k):
    w = (6, 4.4, 1.6, 4.4)[k]
    p = Pic(16, 16).disc(8, 8, w, (206, 140, 20), 6).disc(8 - 0.4, 8, max(0.8, w - 1.2), (255, 214, 60), 4.8)
    if w > 3:
        p.rect(8 - w / 5, 5, 8 + w / 5, 11, (170, 104, 16))
    return outline(p.done())


def can(k):
    p = Pic(16, 16).rect(5, 3, 11, 14, (26, 150, 220)).rect(6, 3, 7.5, 14, (150, 230, 255)).rect(6.5, 1, 9.5, 3, (220, 226, 236))
    p.poly([(9, 5), (6, 9), (8, 9), (7, 13), (10.5, 8), (8.6, 8), (10, 5)], (255, 240, 80) if k else (255, 255, 220))
    return outline(p.done())


YOU = """
.......##.......
......####......
.....######.....
....########....
......####......
......####......
................
................
.#.#.###.#..#...
.#.#.#.#.#..#...
.#.#.#.#.#..#...
..#..#.#.#..#...
..#..#.#.#..#...
..#..###.####...
................
................
""".strip().split("\n")


def you():
    """Points up at the player's car on the grid"""
    a = np.zeros((16, 16, 4), np.uint8)
    for y, row in enumerate(YOU):
        for x, c in enumerate(row):
            if c == "#":
                a[y + 1, x + (y > 6)] = (*((255, 214, 60) if y < 7 else (236, 242, 255)), 255)
    return outline(a)


# ------------------------------------------------------------------- smoke, fire, wind

def smoke(k):
    r, v = (1.8, 2.6, 3.3, 3.0)[k], (232, 206, 176, 146)[k]
    p = Pic(8, 8).disc(4, 4, r, (v - 30, v - 28, v - 20)).disc(3.5, 3.4, r * 0.7, (v, v, min(255, v + 6)))
    a = p.done()
    if k == 3:
        a[(np.add.outer(np.arange(8), np.arange(8)) % 2) == 0] = 0
    return a


def spark(k):
    p = Pic(8, 8)
    n = (3.4, 2)[k]
    p.poly([(4, 4 - n), (4.8, 3.2), (4 + n, 4), (4.8, 4.8), (4, 4 + n), (3.2, 4.8), (4 - n, 4), (3.2, 3.2)], (255, 236, 120)).disc(4, 4, 1, (255, 255, 240))
    return p.done()


def boom(k):
    p, r = Pic(32, 32), np.random.default_rng(9)
    big = (8, 14, 15, 14)[k]
    for rim, share in (((110, 34, 24), 1), ((236, 96, 24), 0.8), ((255, 200, 50), 0.55), ((255, 252, 214), 0.28)):
        if k == 3 and share < 0.7:
            continue
        c = {0: rim, 1: rim, 2: tuple(int(v * 0.85) for v in rim), 3: (84, 78, 84) if share == 1 else (130, 122, 124)}[k]
        for i in range(9):
            a, q = i * 0.7 + k * 0.4, big * 0.52 * r.uniform(0.7, 1.1)
            p.disc(16 + q * math.cos(a), 16 + q * math.sin(a), big * 0.42 * share + 0.6, c)
        if k < 2:
            p.disc(16, 16, big * 0.7 * share, c)
    a = p.done()
    if k == 3:
        a[(np.add.outer(np.arange(32), np.arange(32)) % 2) == 0] = 0
    return a


def tornado(k):
    p = Pic(16, 24)
    for i in range(12):
        y, w = 1.5 + i * 1.9, 7.4 - i * 0.53
        x = 8 + 1.3 * math.sin(i * 0.9 + k * 2.1)
        c = ((176, 150, 122), (214, 192, 160), (138, 112, 92))[(i + k) % 3]
        p.disc(x, y, w, c, 1.5)
    return p.done()


# ------------------------------------------------------------------- the helicopter, the gate

def heli(k):
    p = Pic(32, 32)
    p.rect(15, 16, 17, 30, (196, 150, 20)).rect(11, 28, 21, 30, (230, 60, 50))
    p.disc(16, 13, 5.5, (120, 84, 10), 8.5).disc(15.6, 12.6, 4.8, (250, 204, 40), 7.8).disc(16, 8.6, 3.4, (110, 210, 250), 3).disc(15, 7.8, 1.2, (240, 252, 255))
    p.rect(9.5, 8, 10.5, 19, (60, 60, 72)).rect(21.5, 8, 22.5, 19, (60, 60, 72))
    a = (0.35, 0.35 + math.pi / 4)[k]
    for q in range(2):
        c, s = math.cos(a + q * math.pi / 2) * 14, math.sin(a + q * math.pi / 2) * 14
        p.line(16 - c, 13 - s, 16 + c, 13 + s, 1.7, (44, 44, 56))
    p.disc(16, 13, 1.7, (226, 230, 240))
    return p.done()


def gate():
    p = Pic(32, 8).rect(0, 1, 32, 7, (24, 24, 30))
    for i in range(-1, 6):
        p.poly([(i * 8, 6), (i * 8 + 4, 6), (i * 8 + 8, 2), (i * 8 + 4, 2)], (255, 206, 40))
    p.rect(0, 0, 3, 8, (210, 60, 50)).rect(29, 0, 32, 8, (210, 60, 50))
    a = p.done()
    a[0] = np.where(a[0, :, 3:] > 0, a[0], 0)
    return a


def big(text, w, h, top, low):
    """A big slanted numeral: lit from above, with a rim"""
    f = ImageFont.truetype(FONT, h * S * 1.12)
    m = Image.new("L", (w * S, h * S))
    d = ImageDraw.Draw(m)
    x0, y0, x1, y1 = d.textbbox((0, 0), text, font=f)
    t = Image.new("L", (x1 - x0, y1 - y0))
    ImageDraw.Draw(t).text((-x0, -y0), text, font=f, fill=255)
    m.paste(t.resize(((w - 6) * S, (h - 5) * S)), (3 * S, 2 * S))
    k = np.asarray(m)[S // 2::S, S // 2::S] > 127
    a = np.zeros((h, w, 4), np.uint8)
    for y in range(h):
        u = y / h
        a[y, k[y]] = (*[int(p * (1 - u) + q * u) for p, q in zip(top, low)], 255)
        if h * 0.42 < y < h * 0.50:
            a[y, k[y]] = (255, 255, 255, 255)
    drop = np.zeros_like(k)
    drop[1:, 1:] = k[:-1, :-1]
    a[drop & ~k] = (30, 16, 40, 255)
    return outline(a, (30, 16, 40))


FONT = next(p for p in ("/System/Library/Fonts/Supplemental/Impact.ttf", "/usr/share/fonts/truetype/msttcorefonts/Impact.ttf") if Path(p).exists())


# ------------------------------------------------------------------- packing

GROUPS = [  # a palette each; name, frames, bits a pixel
    ("ITEM", [("OIL", [oil()]), ("WRENCH", [wrench(k) for k in range(4)]), ("COIN", [coin(k) for k in range(4)]), ("CAN", [can(k) for k in range(2)]), ("YOU", [you()])]),
    ("FX", [("SMOKE", [smoke(k) for k in range(4)]), ("SPARK", [spark(k) for k in range(2)]), ("BOOM", [boom(k) for k in range(4)])]),
    ("AIR", [("HELI", [heli(k) for k in range(2)]), ("GATE", [gate()]), ("TORNADO", [tornado(k) for k in range(3)])]),
    ("COUNT", [("N3", [big("3", 24, 32, (255, 120, 90), (200, 20, 40))]), ("N2", [big("2", 24, 32, (255, 230, 110), (240, 120, 20))]),
               ("N1", [big("1", 24, 32, (255, 250, 190), (230, 190, 30))]), ("GO", [big("GO!", 48, 32, (190, 255, 150), (20, 170, 70))])]),
]
DOTS = [(236, 40, 40), (60, 130, 250), (252, 200, 40), (70, 210, 90)]


def index(frames):
    """(16 colours, the frames as indices)"""
    solid = np.concatenate([f[f[..., 3] > 0][:, :3] for f in frames])
    u = np.unique(rgb555(solid))
    if len(u) > 15:
        strip = Image.fromarray(solid[None].astype(np.uint8))
        q = strip.quantize(15, method=Image.Quantize.MEDIANCUT, kmeans=3).convert("RGB")
        u = np.unique(rgb555(np.asarray(q)))
    cols = np.stack([u & 31, u >> 6 & 31, u >> 11 & 31], -1) * 255 / 31
    out = []
    for f in frames:
        d = ((f[..., None, :3].astype(float) - cols) ** 2).sum(-1).argmin(-1) + 1
        out.append(np.where(f[..., 3] > 0, d, 0).astype(np.uint8))
    return np.concatenate([[0], u, np.zeros(15 - len(u), int)]).astype(int), out


def four(a):
    return (a[:, ::2] << 4 | a[:, 1::2]).astype(np.uint8).tobytes()


def title():
    """The logo, on the 40 x 30 tiles of the screen: MEGA RACER, chrome and red, with stripes of speed"""
    W, H = 320, 240
    im = Image.new("RGBA", (W * S, H * S))
    def word(text, x, y, w, h, top, mid, low):
        f = ImageFont.truetype(FONT, 400)
        m0 = Image.new("L", (2200, 600))
        ImageDraw.Draw(m0).text((40, 20), text, font=f, fill=255)
        m0 = m0.crop(m0.getbbox()).resize((w * S, h * S))
        slant = h * S // 4
        m = m0.transform((w * S + slant, h * S), Image.Transform.AFFINE, (1, 0.25, -slant, 0, 1, 0))
        k = np.asarray(m)[S // 2::S, S // 2::S] > 127
        out = np.zeros((h, k.shape[1], 4), np.uint8)
        steps = [top, tuple((a + b) // 2 for a, b in zip(top, mid)), mid, (255, 255, 255), low, tuple(int(v * 0.72) for v in low)]
        cuts = [0.16, 0.32, 0.47, 0.54, 0.78, 1.01]
        for yy in range(h):
            c = steps[next(i for i, q in enumerate(cuts) if yy / h < q)]
            out[yy, k[yy]] = (*c, 255)
        for grow, c in ((2, (24, 14, 44)),):
            p = np.pad(k, 4)
            rim = np.zeros_like(p)
            for dy in range(-grow, grow + 2):
                for dx in range(-grow, grow + 2):
                    rim |= np.roll(np.roll(p, dy, 0), dx, 1)
            big_ = np.zeros((*p.shape, 4), np.uint8)
            big_[rim] = (*c, 255)
            big_[4:-4, 4:-4][k] = out[k]
        return big_, (x - 4, y - 4)
    a = np.zeros((H, W, 4), np.uint8)
    def put(b, at):
        x, y = at
        t = a[y:y + b.shape[0], x:x + b.shape[1]]
        t[b[..., 3] > 0] = b[b[..., 3] > 0]
    put(*word("MEGA", 72, 36, 104, 32, (120, 190, 255), (220, 240, 255), (60, 110, 220)))
    put(*word("RACER", 104, 74, 132, 35, (255, 210, 80), (255, 244, 190), (240, 70, 40)))
    for i, (y, x0, x1) in enumerate(((80, 32, 96), (88, 48, 96), (96, 24, 88), (104, 56, 88))):
        for yy in range(y, y + 3):
            a[yy, x0:x1] = (*((255, 210, 80), (240, 70, 40))[i % 2], 255)
    pal, (ix,) = index([a])
    tiles = ix.reshape(30, 8, 40, 8).swapaxes(1, 2).reshape(1200, 64)
    u, which = np.unique(tiles, axis=0, return_inverse=True)
    assert len(u) <= 160, f"the title has {len(u)} tiles"
    m = np.zeros((48, 64), np.uint8)
    m[:30, :40] = which.reshape(30, 40)
    t = np.zeros((160, 64), np.uint8)
    t[:len(u)] = u
    (ROOT / "images/title.bin").write_bytes(struct.pack("<16H", *pal) + m.tobytes() + (t[:, ::2] << 4 | t[:, 1::2]).astype(np.uint8).tobytes())
    print(f"title: {len(u)} tiles")
    return a


def main():
    cars = b""
    for c in [SHADOW] + CARS:
        v = np.where(c[..., 3] > 0, rgb555(c), 0)
        cars += v.astype("<u2").tobytes()
    (ROOT / "images/cars.bin").write_bytes(cars)

    pals, blob, names, sheet = [], b"", [], []
    for g, items in GROUPS:
        pal, idx = index([f for _, fs in items for f in fs])
        pals.append(pal)
        k = 0
        for name, fs in items:
            h, w = fs[0].shape[:2]
            names.append((name, len(blob), w, h, len(fs), g))
            for f in fs:
                blob += four(idx[k])
                sheet.append(f)
                k += 1
    dots = [0] + [int(rgb555(c)) for c in DOTS] + [int(rgb555((255, 255, 255))), int(rgb555((20, 20, 30)))]
    pals.append(np.array(dots + [0] * (16 - len(dots))))
    names.append(("DOT", len(blob), 4, 4, 4, "DOT"))
    for i in range(4):
        d = np.full((4, 4), i + 1, np.uint8)
        d[0, 0] = d[0, 3] = d[3, 0] = d[3, 3] = 0
        blob += four(d)
    road = int(rgb555((210, 214, 226)))
    pals.append(np.array([0, int(rgb555((20, 20, 30))), road, road] + [0] * 12))
    head = b"".join(struct.pack("<16H", *map(int, p)) for p in pals)
    (ROOT / "images/sprites.bin").write_bytes(head + blob)
    o = ["/* Generated by tools/gen_sprites.py: do not edit by hand. */", "#ifndef SPRITES_H", "#define SPRITES_H", ""]
    o += ["enum {"] + [f"    PAL_{g if g != 'COUNT' else 'COUNT_'}," for g in [g for g, _ in GROUPS] + ["DOT", "MAP"]] + ["    PAL_COUNT", "};", "",
          f"#define SPRITES_BYTES {len(blob)}", "", "/* Offsets in sprites_t's img, the bytes in a frame, and the size */"]
    for name, at, w, h, n, g in names:
        o += [f"#define IMG_{name} {at}u", f"#define IMG_{name}_BYTES {w * h // 2}u", f"#define IMG_{name}_SIZE MODE5_SIZE({w}, {h})"]
    (ROOT / "src/gen/sprites.h").write_text("\n".join(o + ["", "#endif", ""]))
    print(f"sprites: {len(blob)} bytes")
    t = title()
    if "--png" in sys.argv:
        im = Image.new("RGBA", (320, 400), (90, 96, 104, 255))
        x = y = 2
        for f in CARS + [SHADOW] + sheet:
            if x + f.shape[1] > 318:
                x, y = 2, y + 34
            p = Image.fromarray(f)
            im.paste(p, (x, y), p)
            x += f.shape[1] + 2
        p = Image.fromarray(t)
        im.paste(p, (0, 200), p)
        im.resize((960, 1200), 0).save(sys.argv[sys.argv.index("--png") + 1])


if __name__ == "__main__":
    main()
