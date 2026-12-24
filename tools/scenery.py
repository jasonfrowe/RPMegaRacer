"""What stands beside and over the tracks, for make_tracks.py.

on_the_ground() paints what cars never go under, and shadows, into the track's picture. overhead() draws what they do
go under: trees, footbridges and the gantry at the start. Those have 15 colours a track and 160 tiles, so each kind of
tree is one 32 x 32 picture, placed on the tiles' grid."""

import math

import numpy as np
from PIL import Image, ImageDraw

W, H = 512, 384
S = 4                                    # drawn this much larger, then sampled


def canvas(w, h):
    im = Image.new("RGBA", (w * S, h * S))
    return im, ImageDraw.Draw(im)


def finish(im):
    a = np.asarray(im)[S // 2::S, S // 2::S].copy()
    a[..., 3] = np.where(a[..., 3] > 127, 255, 0)
    return a


def disc(d, x, y, r, c):
    d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=c)


def star(d, x, y, r0, r1, n, c, turn=0.0):
    p = []
    for i in range(2 * n):
        a, r = math.pi * i / n + turn, (r1, r0)[i % 2]
        p.append(((x + r * math.cos(a)) * S, (y + r * math.sin(a)) * S))
    d.polygon(p, fill=c)


def oak(k):
    im, d = canvas(32, 32)
    r = np.random.default_rng(5 + k)
    cs = [(16 + 7 * math.cos(a), 16 + 7 * math.sin(a), 6.5 + r.uniform(-1, 1.2)) for a in np.arange(0, 6.28, 0.9)]
    for dark, off, sc in (((18, 62, 34), 0, 1.0), ((34, 98, 40), -1.2, 0.84), ((66, 142, 52), -2.6, 0.52)):
        for x, y, q in cs + [(16, 16, 8)]:
            disc(d, x + off, y + off, q * sc, dark)
    for x, y, q in cs[::2]:
        disc(d, x - 3.6, y - 3.8, 1.3, (120, 186, 74))
    return finish(im)


def palm(k):
    im, d = canvas(32, 32)
    star(d, 16, 16, 4, 14.5, 8, (30, 78, 44), 0.2 + k)
    star(d, 15.4, 15.2, 2.6, 13, 8, (64, 138, 58), 0.2 + k)
    star(d, 15, 14.6, 1.2, 9.5, 8, (142, 196, 84), 0.2 + k)
    disc(d, 15.5, 15.5, 2.2, (120, 74, 36))
    return finish(im)


def pine(k):
    im, d = canvas(32, 32)
    for r, c, t in ((14, (18, 60, 62), 0), (11.5, (36, 98, 84), 0.2), (8.5, (24, 74, 70), 0.1), (6.5, (222, 238, 250), 0.3),
                    (4, (60, 128, 106), 0), (2, (250, 252, 255), 0)):
        star(d, 16 - (14 - r) * 0.12, 16 - (14 - r) * 0.14, r * 0.72, r, 10, c, t + k)
    return finish(im)


def crate(k):
    im, d = canvas(32, 32)
    for i in range(2):
        c = ((190, 62, 48), (40, 120, 176), (226, 160, 44), (70, 140, 96))[(k * 2 + i) % 4]
        y = 2 + i * 15
        d.rectangle([1 * S, y * S, 31 * S - 1, (y + 13) * S - 1], fill=tuple(v // 2 for v in c))
        d.rectangle([2 * S, (y + 1) * S, 30 * S - 1, (y + 11) * S - 1], fill=c)
        for x in range(4, 30, 4):
            d.rectangle([x * S, (y + 1) * S, (x + 1) * S - 1, (y + 11) * S - 1], fill=tuple(v // 2 for v in c))
    return finish(im)


def tower(k):
    im, d = canvas(32, 32)
    rim = ((60, 230, 250), (250, 60, 180))[k % 2]
    d.rectangle([1 * S, 1 * S, 31 * S - 1, 31 * S - 1], fill=rim)
    d.rectangle([2 * S, 2 * S, 30 * S - 1, 30 * S - 1], fill=(22, 18, 44))
    d.rectangle([5 * S, 5 * S, 27 * S - 1, 27 * S - 1], fill=(44, 40, 84))
    for y in range(7, 25, 4):
        for x in range(7, 25, 4):
            if (x * 7 + y * 3 + k * 5) % 11 < 6:
                d.rectangle([x * S, y * S, (x + 2) * S - 1, (y + 2) * S - 1], fill=(250, 220, 90))
    return finish(im)


def rock(k):
    im, d = canvas(32, 32)
    r = np.random.default_rng(31 + k)
    rad = r.uniform(9.5, 14, 9)
    for sc, off, c in ((1, 0, (30, 20, 26)), (0.84, -0.8, (84, 58, 58)), (0.52, -2.4, (132, 94, 84))):
        d.polygon([((16 + off + sc * q * math.cos(i * 0.698)) * S, (16 + off + sc * q * math.sin(i * 0.698)) * S)
                   for i, q in enumerate(rad)], fill=c)
    if k:
        d.line([(9 * S, 20 * S), (15 * S, 15 * S), (22 * S, 18 * S)], fill=(255, 140, 30), width=S)
    return finish(im)


PROPS = dict(oak=oak, palm=palm, pine=pine, crate=crate, tower=tower, rock=rock)


def props(spec, theme, out):
    """[(left, top, kind)] on the 16 px grid, clear of the road but for a few leaves"""
    r = np.random.default_rng(sum(map(ord, spec["name"])))
    boxy = theme["prop"] in ("crate", "tower")
    spots = [(x, y) for y in range(-16, H - 8, 16) for x in range(-16, W - 8, 16)]
    r.shuffle(spots)
    took = []
    for x, y in spots:
        x0, x1, y0, y1 = max(x, 0), min(x + 32, W), max(y, 0), min(y + 32, H)
        worst = out[y0:y1, x0:x1].max() if boxy else out[min(max(y + 16, 0), H - 1), min(max(x + 16, 0), W - 1)] + 12
        if worst > (-8 if boxy else -3):
            continue
        if any(abs(x - a) < 32 and abs(y - b) < 32 for a, b, _ in took):
            continue
        # thinner far from the road
        if worst < -40 and r.random() < 0.35:
            continue
        took.append((int(x), int(y), int(r.integers(2))))
    return took[: spec.get("props", 60)]


def shade(img, mask, colour, a):
    m = (np.clip(mask, 0, 1) * a)[..., None]
    img[:] = img * (1 - m) + np.array(colour, float) * m


def on_the_ground(img, spec, theme, out):
    for x, y, k in props(spec, theme, out):
        a = PROPS[theme["prop"]](k)[..., 3] > 0
        mask = np.zeros((H + 96, W + 96))
        for s in range(1, 6):
            mask[y + 32 + s:y + 64 + s, x + 32 + s:x + 64 + s] = np.maximum(mask[y + 32 + s:y + 64 + s, x + 32 + s:x + 64 + s], a)
        shade(img, mask[32:32 + H, 32:32 + W], theme.get("shade", (0, 0, 0)), 0.42)


def put(over, a, x, y):
    x0, y0 = max(0, -x), max(0, -y)
    x1, y1 = min(a.shape[1], W - x), min(a.shape[0], H - y)
    if x0 >= x1 or y0 >= y1:
        return
    part, to = a[y0:y1, x0:x1], over[y + y0:y + y1, x + x0:x + x1]
    solid = part[..., 3] > 0
    to[solid] = part[solid]


def across(road, path, i):
    """The road where it runs along x or y: (vertical span?, centre along it, from, to)"""
    x, y, h = int(path["x"][i]), int(path["y"][i]), int(path["h"][i])
    span = abs((h + 32) % 128 - 32) > 20             # running left or right: it's spanned top to bottom
    line = road[:, x] if span else road[y]
    a = b = y if span else x
    while a > 0 and line[a - 1] > -1:
        a -= 1
    while b < len(line) - 1 and line[b + 1] > -1:
        b += 1
    return span, (x if span else y), a - 6, b + 7


def deck(img, over, theme, road, path, i, start):
    span, c, a, b = across(road, path, i)
    a, b = a // 8 * 8, (b + 7) // 8 * 8
    wide = 16
    n = b - a
    pic = np.zeros((n, wide, 4), np.uint8)
    pic[..., 3] = 255
    if start:                                        # the gantry: a truss with a checked board
        pic[..., :3] = (40, 42, 56)
        q = np.add.outer(np.arange(n) // 4, np.arange(wide) // 4) % 2
        pic[:, 4:12, :3] = np.where(q[:, 4:12, None] == 1, 244, 20)
        pic[:, (0, 15), :3] = (150, 156, 176)
        pic[::8, (1, 2, 13, 14), :3] = (150, 156, 176)
    else:                                            # a footbridge: planks between rails
        pic[..., :3] = (150, 112, 70)
        pic[::4, :, :3] = (112, 80, 52)
        pic[:, (0, 1, 14, 15), :3] = (212, 214, 226)
        pic[:, (2, 13), :3] = (70, 52, 44)
    pic[:6, :, :3] = pic[-6:, :, :3] = (92, 96, 116)
    if not span:
        pic = pic.swapaxes(0, 1)
    along = c // 8 * 8 - 8
    x, y = (along, a) if span else (a, along)
    mask = np.zeros((H, W))
    h, w = pic.shape[:2]
    mask[max(0, y + 8):y + h + 8, max(0, x + 7):x + w + 7] = 1
    shade(img, mask, theme.get("shade", (0, 0, 0)), 0.5)
    put(over, pic, x, y)


def overhead(img, spec, theme, road, out, path):
    over = np.zeros((H, W, 4), np.uint8)
    for x, y, k in props(spec, theme, out):
        put(over, PROPS[theme["prop"]](k), x, y)
    for f in spec.get("bridges", ()):
        deck(img, over, theme, road, path, int(f * path["n"]), False)
    deck(img, over, theme, road, path, 3, True)
    return over
