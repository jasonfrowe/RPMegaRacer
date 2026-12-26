#!/usr/bin/env python3
"""Films the game for README.md and for Discord (10 MB at most, free): docs/mega_racer.gif.

  .venv/bin/python tools/make_gif.py [--sheet FILE]     --sheet: a picture of every tenth frame, to look it over

Each scene is an emulator script, filmed at 20 frames a second. Needs numpy and Pillow.
"""

import argparse
import tempfile
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tests"))
from run import CAR, CAREER, COUNTDOWN, FINISHED, SHOP, Game, emu  # noqa: E402

OUT = ROOT / "docs/mega_racer.gif"
EVERY = 3        # of the game's 60 frames a second
ALIKE = 30       # how far apart two colours must be, of 255
CUT = 46         # Racer.cut: 2 is on the way in to a shortcut


class Film(Game):
    def film(self, seconds, *then):
        """Then: (after so many seconds, a script's lines)"""
        then = dict(then)
        for k in range(round(seconds * 60 / EVERY)):
            for at in [a for a in then if a * 60 / EVERY <= k]:
                self(*then.pop(at))
            self.n = getattr(self, "n", 0) + 1
            self(f'shot "{self.out}/{self.n:04}.png"', f"run {EVERY}")
        return self

    def driven(self, track, frames):
        """A race with the AI at the wheel, so many frames in"""
        return self("run 40", "poke autopilot_drs 1", f"poke debug_track {track}").state(COUNTDOWN).state(2)("poke autopilot 1", f"run {frames}")


def title(g):
    g("run 185").film(1.1)


def start(g):
    g("run 40", "poke debug_track 1").state(COUNTDOWN)("run 150", "poke autopilot 1").film(2.2)


def desert(g):
    g.driven(2, 560).film(1.6)


def harbour(g):
    g.driven(3, 305).film(1.4)


def shortcut(g):
    g.driven(4, 200)(f"wait racers+{CUT} 2 5500", "run 34").film(2.1)


def crash(g):
    """Flat out along the straight, and nobody turns"""
    g.driven(1, 200)(f"wait racers+{CAR['lap']} 2 900", "poke autopilot 0", "press space")
    for car, x, y in ((1, 338, 56), (2, 362, 70), (3, 390, 58)):  # out of the way
        g.poke("x", x << 8, 4, car).poke("y", y << 8, 4, car)
    g.place(262, 62, vx=0x10000 - 500, heading=64)("run 52").film(2.5)


def garage(g):
    g.race().finish(1).tap().state(SHOP)("run 12", f"poke career+{CAREER['wrenches']} 14 1 0 2 0", "press s", "run 2", "release s", "run 5",
                                        "press w", "run 2", "release w", "run 5")
    g.film(1.5, (0.3, ["press space"]), (0.4, ["release space"]), (0.7, ["press s"]), (0.8, ["release s"]), (1.0, ["press space"]), (1.1, ["release space"]))


def neon(g):
    g.driven(5, 420).film(1.5)


def lava(g):
    g.driven(6, 440).film(1.5)


SCENES = [title, start, desert, harbour, shortcut, crash, garage, neon, lava]


def shoot(scene):
    with tempfile.TemporaryDirectory() as tmp:
        g = Film(tmp)
        scene(g)
        f = Path(tmp) / "s.txt"
        f.write_text("\n".join(g.s) + "\n")
        r = emu("--memseed", 1, "--save-file", Path(tmp) / "t.sav", "--script", f)
        if r.returncode:
            sys.exit(f"{scene.__name__}: {r.stderr}")
        ims = [Image.open(p).convert("RGB") for p in sorted(Path(tmp).glob("*.png"))]
    # GIFs hate speckle, such as the grass has. Of colours alike, only the commonest is kept: a palette for the whole scene.
    raw = [np.asarray(im).astype(int) @ (65536, 256, 1) for im in ims]
    seen, count = np.unique(np.stack(raw), return_counts=True)
    rgb = np.stack([seen >> 16, seen >> 8 & 255, seen & 255], 1)
    kept = np.zeros((0, 3), int)
    for c in rgb[np.argsort(-count)]:
        if len(kept) < 255 and (not len(kept) or ((kept - c) ** 2).sum(1).min() > ALIKE ** 2):
            kept = np.vstack([kept, c])
    to = ((rgb[:, None] - kept[None]) ** 2).sum(2).argmin(1).astype(np.uint8)
    out = []
    for r in raw:
        im = Image.fromarray(to[np.searchsorted(seen, r)].repeat(2, 0).repeat(2, 1), "P")
        im.putpalette(kept.astype(np.uint8).tobytes())
        out.append(im)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sheet")
    a = ap.parse_args()
    with ThreadPoolExecutor(5) as pool:
        ims = [im for scene in pool.map(shoot, SCENES) for im in scene]
    ims[0].save(OUT, save_all=True, append_images=ims[1:], duration=EVERY * 1000 // 60, loop=0, optimize=False, disposal=1)
    mb = OUT.stat().st_size / 1e6
    print(f"{OUT.relative_to(ROOT)}: {len(ims)} frames, {len(ims) * EVERY / 60:.1f} s, {mb:.1f} MB")
    if a.sheet:
        few = ims[::10]
        sheet = Image.new("RGB", (6 * 320, -(-len(few) // 6) * 240))
        for i, im in enumerate(few):
            sheet.paste(im.convert("RGB").resize((320, 240)), (i % 6 * 320, i // 6 * 240))
        sheet.save(a.sheet)
    if mb >= 10:
        sys.exit("too big for Discord")


if __name__ == "__main__":
    main()
