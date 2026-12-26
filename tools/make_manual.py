#!/usr/bin/env python3
"""Makes the manual's pictures and its PDF: docs/manual/.

  .venv/bin/python tools/make_manual.py          the pictures, from the game as built, and the PDF
  .venv/bin/python tools/make_manual.py --pdf    only the PDF, after a change to manual.html

Needs Pillow, and Google Chrome to print the PDF. The text is docs/manual/manual.html.
"""

import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tests"), str(ROOT / "tools")]
import gen_sprites as gs  # noqa: E402
from run import CAREER, COUNTDOWN, FINISHED, FLAG, RACING, SCORES, SHOP, Game, emu, no_pickups  # noqa: E402

MAN = ROOT / "docs/manual"
IMG = MAN / "img"
PDF = MAN / "RP_Mega_Racer_Manual_5x7.pdf"
CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"


def career():
    """A whole race, well driven, then the garage; and the title and the table with what was won"""
    g = Game(IMG)
    g("run 60", "poke saved+3 6", f"poke career+{CAREER['up']} 4 4 4 4", "poke autopilot_drs 1", "poke debug_track 1").state(COUNTDOWN)
    g("run 100").shot("grid").state(RACING)("poke autopilot 1", "run 330").shot("race").state(FLAG, 5000)("run 40").tap().state(FINISHED, 5)("run 400").shot("results")
    g("poke career 30 2").tap().state(SHOP)("run 12", f"poke career+{CAREER['wrenches']} 9 3 1 2 0").tap("s").tap("w").shot("garage")
    return g


def table():
    g = Game(IMG)
    races = [2712, 4230, 2772, 4356, 3411, 4590]
    g("run 105", "poke saved+3 6", "poke saved+46 " + " ".join(f"{v & 255} {v >> 8}" for v in races)).tap("s").tap("d").shot("title")
    return g("poke state_timer " + "219 5").state(SCORES)("run 5").shot("scores")


def crash():
    g = Game(IMG).race()("run 70")("run 1").place(300, 48, vy=0x10000 - 620)
    return g("wait stat_crashes 1 60", "run 16").shot("crash")("run 50").shot("heli")


def gate():
    g = Game(IMG).race(4)("run 200", "wait gate_open 0 1200").poke("wp", 130).place(400, 205, heading=0)("run 3").shot("gate_shut")
    no_pickups(g("wait gate_open 1 1200"))
    return g.place(400, 196, vy=0x10000 - 300)("press space", "run 8").shot("gate_open")


def pause():
    return Game(IMG).race(5)("poke autopilot 1", "run 300").tap("enter").shot("pause")


def looks(n):
    return lambda: Game(IMG).race(n)("poke autopilot 1", "run 500").shot(f"race{n}")


def capture(job):
    with tempfile.TemporaryDirectory() as tmp:
        f = Path(tmp) / "s.txt"
        f.write_text("\n".join(job().s) + "\n")
        r = emu("--memseed", 1, "--save-file", Path(tmp) / "t.sav", "--script", f)
    if r.returncode:
        sys.exit(r.stderr)


def pictures():
    with ThreadPoolExecutor(5) as pool:
        list(pool.map(capture, [career, table, crash, gate, pause] + [looks(n) for n in range(2, 7)]))
    Image.open(IMG / "race.png").convert("RGB").crop((0, 0, 320, 16)).save(IMG / "hud.png")
    # The tracks from above
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([sys.executable, ROOT / "tools/make_tracks.py", "--png", tmp], check=True, stdout=subprocess.DEVNULL)
        for n in range(1, 7):
            Image.open(Path(tmp) / f"track{n}.png").convert("RGB").save(IMG / f"track{n}.png", optimize=True)
    # What's on the road
    frames = {name: fs[0] for _, items in gs.GROUPS for name, fs in items}
    for name in ("OIL", "WRENCH", "COIN", "CAN", "TORNADO", "HELI", "BOOM"):
        Image.fromarray(frames[name]).save(IMG / f"spr_{name.lower()}.png")
    for name, car in zip(("you", "blue", "gold", "viper"), gs.CARS):
        Image.fromarray(car).save(IMG / f"car_{name}.png")
    logo = Image.fromarray(gs.title())
    logo.crop(logo.getbbox()).save(IMG / "logo.png")
    # A boost pad, off the track itself
    Image.open(IMG / "track1.png").crop(PAD).save(IMG / "spr_pad.png")


PAD = (0, 0, 32, 32)  # found by find_pad()


def find_pad():
    """Where MEGA OVAL's first pad is, from its file: see track_ram_t"""
    import struct
    ram = (ROOT / "tracks/built/track1.bin").read_bytes()[:-768][-8570:]
    at = ram[8529]
    x, y = struct.unpack_from("<h", ram, 6528 + 2 * at)[0], struct.unpack_from("<h", ram, 7028 + 2 * at)[0]
    return x - 14, y - 14, x + 14, y + 14


def pdf():
    subprocess.run([CHROME, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--virtual-time-budget=4000",
                    f"--print-to-pdf={PDF}", (MAN / "manual.html").as_uri()], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print(f"{PDF.relative_to(ROOT)}: {PDF.stat().st_size:,} bytes")


if __name__ == "__main__":
    PAD = find_pad()
    if "--pdf" not in sys.argv:
        pictures()
    pdf()
