#!/usr/bin/env python3
"""Runs the tests in the emulator, six at a time: about a minute in all.

  tests/run.py              everything
  tests/run.py gate oil     some; --list names them
  tests/run.py --out DIR    keeps the screenshots there

A test is a function that writes an emulator script with a Game's help, and is checked by the emulator as it goes. The
six races are all driven by the AI, and checked for lap counts, crashes and dropped frames."""

import argparse
import math
import re
import resource
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build/llvm-mos/release/RPMegaRacer"
ROM, EMU = BUILD / "RPMegaRacer.rp6502", BUILD / "rp6502-emu"
LAUNCHER = BUILD.parent / "testlauncher/testlauncher.rp6502"

# Offsets in Racer (src/race.h, and Car in src/car.h) and career_t
CAR = dict(x=0, y=4, vx=8, vy=10, heading=12, speed=14, slip=23, spin=24, wp=31, lap=32, progress=33, place=35, finished=36)
CAREER = dict(score=0, wrenches=2, up=3, credits=7, round=8, races=9)
TITLE, COUNTDOWN, RACING, FLAG, FINISHED, SHOP, OVER, SCORES = range(8)


CPU = 45  # seconds: a race takes 15. Not by the clock, which a busy computer stretches


def emu(*args):
    """Runs the emulator; one that hangs is stopped by its limit of CPU time"""
    return subprocess.run([EMU, ROM, *map(str, args)], capture_output=True, text=True, timeout=240,
                          preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CPU, (CPU, CPU)))


def le(v, n):
    return " ".join(str(v >> 8 * i & 255) for i in range(n))


class Game:
    def __init__(self, out):
        self.s, self.out = ["seed 3"], out

    def __call__(self, *lines):
        self.s += lines
        return self

    def tap(self, key="space", then=6):
        return self(f"press {key}", "run 2", f"release {key}", f"run {then}")

    def pad(self, button, then=6):
        """The same on the gamepad, once it's connected"""
        return self(f"pad 0 press {button}", "run 2", f"pad 0 release {button}", f"run {then}")

    def state(self, n, frames=600):
        return self(f"wait game_state {n} {frames}")

    def race(self, track=1):
        """From the title to the first frame of a race, with the rivals out of the way"""
        return self("run 40", f"poke debug_track {track}").state(COUNTDOWN).state(RACING)("run 2")

    def poke(self, field, v, n=1, car=0):
        return self(f"poke racers+{CAR[field]}+{car}*sizeof(racers)//4 {le(v, n)}")

    def place(self, x, y, vx=0, vy=0, heading=0, car=0):
        return self.poke("x", x << 8, 4, car).poke("y", y << 8, 4, car).poke("vx", vx, 2, car).poke("vy", vy, 2, car).poke("heading", heading << 8, 2, car)

    def shot(self, name):
        return self(f'shot "{self.out}/{name}.png"')

    def finish(self, place):
        """The player crosses the line for the last time in that place"""
        self(f"poke finish_order {place - 1}")
        return self.poke("lap", 6).state(FLAG, 60)("run 40").tap().state(FINISHED, 5)("run 100")


def wrench(g):
    """A wrench is worth picking up, and a canister fills the DRS"""
    g.race()("poke pickups+4 0 0").place(300, 60)
    g("poke pickups " + le(300, 2) + " " + le(60, 2) + " 0 0", "run 8", f"peek career+{CAREER['wrenches']} 1", "peek career 10 0")


def oil(g):
    """A slick takes the grip away (run_script() reads the dump)"""
    g.race().place(300, 60, vx=0xFE00, heading=64)
    g("poke oil_x " + le(290, 2), "poke oil_y " + le(60, 2), "run 5", "dump racers+23 2").shot("oil")


def crash(g):
    """Straight into the top wall: a blast, the helicopter, and back on the road"""
    g.race().place(300, 50, vy=0x10000 - 620)
    g("wait stat_crashes 1 30", "run 14").shot("crash")("run 40").shot("heli")
    g("wait stat_rescues 1 120", "peek stat_crashes 1").shot("back")


def rescue(g):
    g.race().tap("r")("wait stat_rescues 1 120", "peek stat_crashes 0")


def no_pickups(g):
    """None on the road for a while: their points would spoil a count"""
    return g(*[f"poke pickups+{6 * i + 5} 255" for i in range(4)])


def gate(g):
    """CALDERA's shortcut: shut it's a wall; open, it leads to a later part of the lap"""
    g.race(6).place(112, 180, heading=128).poke("wp", 40).poke("lap", 1)
    g("wait gate_open 0 1200", "press space", "run 40", "release space").shot("gate_shut")
    no_pickups(g("wait gate_open 1 1200", "poke career 0 0")).place(112, 178, vy=400, heading=128)
    g("press space", "wait career 25 120", "release space").shot("gate_through")


def join(g):
    """However the car comes out of FROSTBITE's shortcut, it's counted: else the lap is lost"""
    g.race(4)("poke no_crash 1")
    # 34 px from where the line joins the road again, to one side: then on along the road
    no_pickups(g("wait gate_open 1 1200")).poke("wp", 130).poke("lap", 2).place(400, 181)("poke career 0 0", "run 1")
    g.place(432, 144, vx=300, vy=0x10000 - 200, heading=224)("run 3").shot("join")("wait career 25 40")


def win(g):
    """Win, buy an engine, race on the next track; the save remembers it"""
    g.race().shot("race").finish(1).shot("results")
    g(*[f"dump racers+{CAR['place']}+{i}*sizeof(racers)//4 1" for i in range(4)])  # run_script() checks they differ
    g("peek racers+35 1").tap().state(SHOP)("run 12", f"poke career+{CAREER['wrenches']} 9").tap("s").tap("w").shot("shop")
    g.tap()(f"peek career+{CAREER['up']} 1", f"peek career+{CAREER['wrenches']} 7", "peek current_track 2")
    g.shot("bought").tap("w").tap("space", 0).state(COUNTDOWN)


def flag(g):
    """The race stays up after the flag, even with the gas held, until a new press; and nothing scores meanwhile"""
    g.race()("press space", "run 20", "poke finish_order 0").poke("lap", 6).state(FLAG, 60)("run 5", "poke career 0 0").shot("flag")
    g("run 1000", f"peek game_state {FLAG}", "peek career 0 0").shot("flag_later")
    g("release space", "run 5", f"peek game_state {FLAG}").tap().state(FINISHED, 5)


def tracks(g):
    """Every track is open from the start, both ways round"""
    g("run 40", "peek title_track 1").tap("a")("peek title_track 6").shot("open")
    for n in 1, 2, 3, 4, 5, 6, 1:
        g.tap("d")(f"peek title_track {n}")


def caldera(g):
    """A career that starts at CALDERA has its second round after six wins, not one"""
    g.race(6)
    for n in range(1, 8):
        g.finish(1).tap().state(SHOP)("run 12", f"peek career+{CAREER['races']} {n}", f"peek career+{CAREER['round']} {n // 6}", f"peek current_track {(n - 1) % 6 + 1}")
        if n < 7:
            g("poke cursor 5").tap("space", 0).state(RACING, 900)("run 2")


PARTS = ("engine", "gearbox", "tyres", "turbo")


def garage(out):
    """Every step of every part makes a difference, more than the last"""
    def one(job):
        part, n = job
        g = Game(out).race()(f"poke career+{CAREER['up'] + part} {n}", "poke no_crash 1")
        if part == 0:       # its power
            g("run 5", "dump racers+19 2")
        elif part == 1:     # speed off the line
            g("press space", "run 20", "dump racers+14 2").shot(f"start{n}")
        elif part == 2:     # how far it turns, flat out
            g.place(300, 60, vx=0xFE00, heading=64)("poke player_steer 0", "press space", "press a", "run 6", "dump racers+12 2")
        else:               # DRS: how long, and how strong
            g("poke racers+61 240", "press c", "run 3", "release c", "dump racers+62 1", "dump racers+19 2")
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "s.txt"
            f.write_text("\n".join(g.s) + "\n")
            r = emu("--save-file", Path(tmp) / "t.sav", "--script", f)
        b = bytes(int(x, 16) for x in re.findall(r"\b[0-9A-Fa-f]{2}\b", r.stdout))
        if r.returncode or len(b) < 2:
            return r.stderr[-200:]
        return (b[0], b[1] + 256 * b[2]) if part == 3 else (b[0] + 256 * b[1],)
    jobs = [(p, n) for p in range(4) for n in range(5)]
    with ThreadPoolExecutor(3) as pool:
        got = dict(zip(jobs, pool.map(one, jobs)))
    for p, name in enumerate(PARTS):
        steps = [got[p, n] for n in range(5)]
        if any(isinstance(s, str) for s in steps) or not all(y > x for a, b in zip(steps, steps[1:]) for x, y in zip(a, b)):
            return f"{name}: {steps}"


def cash(g):
    """Wrenches for points: five at a time, or all of them with every upgrade"""
    g.race()("poke career 0 0").finish(1).tap().state(SHOP)("run 12", f"poke career+{CAREER['wrenches']} 12", "poke career 0 0", "poke cursor 4").tap()
    g(f"peek career+{CAREER['wrenches']} 7", "peek career 100 0").shot("cash")(f"poke career+{CAREER['up']} 4 4 4 4").tap()
    g(f"peek career+{CAREER['wrenches']} 0", "peek career 240 0").tap()("peek career 240 0").tap("s").shot("cashed").tap("space", 0).state(COUNTDOWN)


def lose(g):
    """Three races lost, with two hearts in reserve, then one, then none: the end"""
    g.race()
    for k in range(3):
        g(f"peek career+{CAREER['credits']} {2 - k}", "run 10").shot(f"hearts{2 - k}").finish(3).tap()
        if k < 2:
            g.state(SHOP)("run 12", f"poke career+{CAREER['wrenches']} 0", "run 2", "poke cursor 5").tap("space", 0).state(RACING, 900)("run 2")
    g.state(OVER)("run 5", "peek current_track 1").shot("over")


def table(g):
    g.race()("poke career 255 20", f"poke career+{CAREER['credits']} 0").finish(2).tap().state(OVER)("run 30").shot("high_score")
    g.tap("w").tap("space").tap("space").tap("space", 0).state(SCORES)("run 5", "peek saved+4 66 65 65").shot("scores")
    g("run 30").tap("space", 0).state(TITLE)("run 30").tap("space", 0).state(COUNTDOWN)


def paused(g):
    """START pauses and resumes; the menu resumes, or quits to the title"""
    g.race()("run 30").tap("enter")("peek paused 1").shot("paused").tap("enter")("peek paused 0", "run 5")
    g.tap("enter").tap("space")("peek paused 0", "peek game_state 2", "run 5")
    g.tap("enter").tap("s")("peek pause_quit 1").tap("w")("peek pause_quit 0").tap("s").shot("quit").tap("space").state(TITLE)


def pause_grid(g):
    """The countdown pauses too, and stands still; it goes on, or quits to the title"""
    g("run 40", "poke debug_track 1").state(COUNTDOWN)("wait state_timer 150 200").tap("enter")("peek paused 1", "dump state_timer 1", "run 200").shot("pause_grid")
    g(f"peek game_state {COUNTDOWN}", "dump state_timer 1").tap("enter")("peek paused 0", "run 10").shot("pause_grid_on").state(RACING, 200)
    g("run 5").tap("enter").tap("s").tap().state(TITLE)("run 40", "poke debug_track 1").state(COUNTDOWN)("run 20").tap("p").tap("s").tap("enter").state(TITLE)


def pause_shop(g):
    """The garage has the menu, and is as it was after it; Enter chooses there, and doesn't pause"""
    g.race().finish(1).tap().state(SHOP)("run 12", f"poke career+{CAREER['wrenches']} 9", "poke cursor 1").tap("enter")("peek paused 0", f"peek career+{CAREER['up'] + 1} 1")
    g.tap("escape")("peek paused 1").shot("pause_shop").tap("escape")("peek paused 0", "peek cursor 1").shot("pause_shop_back")
    g.tap("p").tap("enter")("peek paused 0", "peek cursor 1", f"peek career+{CAREER['up'] + 1} 1", f"peek career+{CAREER['wrenches']} 7")
    g.tap("p").tap("s").tap("enter").state(TITLE)("peek paused 0", "run 20").shot("pause_shop_title")


def pad(g):
    """The gamepad's A goes on everywhere; Start only pauses; B comes back from the records"""
    g("pad 0 connect western sticks", "run 40").pad("start")(f"peek game_state {TITLE}").pad("x")(f"peek game_state {SCORES}", "run 30").shot("pad_records")
    g.pad("start")(f"peek game_state {SCORES}").pad("b").state(TITLE, 60)("run 40").pad("a", 0).state(COUNTDOWN)("run 20").pad("start")("peek paused 1").pad("b")("peek paused 0")
    g.state(RACING)("run 2", "poke finish_order 0").poke("lap", 6).state(FLAG, 60)("run 140").shot("pad_flag").pad("start")(f"peek game_state {FLAG}").pad("a").state(FINISHED, 5)
    g("run 100").pad("start")(f"peek game_state {FINISHED}").pad("a").state(SHOP)("run 12", f"poke career+{CAREER['wrenches']} 9", "poke cursor 0")
    g.pad("start")("peek paused 1").pad("start")("peek paused 0", f"peek career+{CAREER['up']} 0").pad("a")(f"peek career+{CAREER['up']} 1")
    g("poke cursor 5").pad("a", 0).state(COUNTDOWN)


def no_quit(g):
    """Without a launcher the title has no QUIT: up from the first row is LEVEL, and B or Esc does nothing"""
    g("run 60").tap("escape").tap("w").shot("no_quit")("run 5", "peek game_state 0").tap("space").state(COUNTDOWN)


def leave(out):
    """Started from a launcher, QUIT is the title's last line, B points at it, and it goes back to the launcher"""
    errs = []
    for key in "w", "escape":
        with tempfile.TemporaryDirectory() as tmp:
            for rom in ROM, LAUNCHER:
                shutil.copy(rom, tmp)
            f = Path(tmp) / "s.txt"
            f.write_text(f'run 120\npress {key}\nrun 2\nrelease {key}\nrun 6\nshot "{out}/leave_{key}.png"\ndump xram:0 65536\npress space\nrun 90\nexpect exit 42\n')
            r = subprocess.run([EMU, LAUNCHER.name, "--mute", "--script", f, "--", ROM.name], cwd=tmp, capture_output=True, text=True, timeout=60)
            xram = bytes(int(x, 16) for x in re.findall(r"\b[0-9A-F]{2}\b", r.stdout))  # letters and colours in turn
            if r.returncode or not re.search(b"Q.U.I.T.", xram, re.S):
                errs.append(f"{key}: {len(xram)} bytes {r.stdout[-200:]}{r.stderr[-200:]}")
    return " ".join(errs)


def title(g):
    """The title's race goes on, then the scores, then another"""
    g("run 300").shot("title").state(SCORES, 1500)("run 5").shot("records").state(TITLE, 800)("run 300").shot("title2")


def laps(g):
    """Backing over the line and across again is no lap"""
    g.race()("poke career 0 0").poke("lap", 2).poke("wp", 0)("run 2")
    g.poke("lap", 1)("run 10", "peek racers+36 0")


RECORDS = 46  # in the save: six races, in frames


def record(g):
    """A win sets a record, for the whole race, and a slower win or a quicker second place doesn't"""
    g.race()("poke career 0 0", "poke race_clock " + le(3000, 2)).finish(1)
    g("dump saved+46 2").shot("record").tap().state(SHOP)("run 12")
    for place, clock in (2, 2000), (1, 4000), (1, 2500):
        g("poke current_track 1", "poke cursor 5").tap("space", 0).state(RACING, 900)("run 2", "poke race_clock " + le(clock, 2)).finish(place)("dump saved+46 2").tap().state(SHOP)("run 12")


def clear(g):
    """The table opens from the title, and clears the records if told to, but not the drivers"""
    g("run 40", f"poke saved+{RECORDS + 4} 9 9").tap("c")(f"peek game_state {SCORES}").shot("clear").tap("c").shot("clear_sure")
    g("run 700", f"peek game_state {SCORES}").tap("space")(f"peek saved+{RECORDS + 4} 9 9", f"peek game_state {SCORES}")
    g.tap("c").tap("w")(f"peek saved+{RECORDS + 4} 0 0", "peek saved+4 82 80 77").shot("cleared")("run 20").tap("c")(f"peek game_state {SCORES}")
    g("run 20").tap("space").state(TITLE, 60)
    g("run 40", f"poke saved+{RECORDS + 4} 9 9").tap("c").tap("c").tap("escape")(f"peek game_state {SCORES}", f"peek saved+{RECORDS + 4} 9 9").tap("escape").state(TITLE, 60)


def grid(track):
    """GO! and the numbers keep off the cars: a picture of each grid"""
    def test(g):
        g("run 40", f"poke debug_track {track}").state(COUNTDOWN)("run 30").shot(f"grid{track}")
    test.__doc__, test.__name__ = grid.__doc__, f"grid{track}"
    return test


def yours(g):
    """An arrow under your car on the grid, that goes when GO! does (top[22] is its sprite, six bytes each with y at 2, and 300 is off the screen)"""
    g("run 40", "poke debug_track 1").state(COUNTDOWN)("run 30", "dump top+134 2").state(RACING)("run 20", "dump top+134 2").shot("yours")
    g("run 60", "peek top+134 " + le(300, 2))


def looks(track):
    def test(g):
        g.race(track)(f"poke autopilot 1", "run 420").shot(f"track{track}")
    test.__doc__ = "A picture of the track, raced"
    test.__name__ = f"look{track}"
    return test


TESTS = {f.__name__: f for f in [wrench, oil, crash, rescue, gate, join, win, flag, tracks, caldera, cash, lose, table, paused, pause_grid, pause_shop, pad, no_quit, title, laps, record, clear, yours] + [f(n) for n in range(1, 7) for f in (looks, grid)]}


def run_script(name, out):
    g = Game(out)
    TESTS[name](g)
    with tempfile.TemporaryDirectory() as tmp:
        f = Path(tmp) / "s.txt"
        f.write_text("\n".join(g.s) + "\n")
        r = emu("--save-file", Path(tmp) / "t.sav", "--script", f)
        if r.returncode:
            m = re.search(r"(?:line |:)(\d+)", r.stderr + r.stdout)
            at = f"  at: {g.s[int(m[1]) - 1]}" if m and int(m[1]) <= len(g.s) else ""
            return (r.stdout[-300:] + r.stderr[-300:]).strip() + at
        dumped = [int(x, 16) for x in re.findall(r"^([0-9A-Fa-f]{2})\b", r.stdout, re.M)]
        if name == "win" and sorted(dumped) != [1, 2, 3, 4]:
            return f"places {dumped}"
        if name == "record":
            times = [int(b + a, 16) for a, b in re.findall(r"^(\w\w) (\w\w)$", r.stdout, re.M)]
            if len(times) != 4 or not 3000 <= times[0] < 3020 or times[1:3] != [times[0]] * 2 or not 2500 <= times[3] < 2520:
                return f"records {times}"
        if name == "yours" and any(not 60 < y < 200 for y in (int(b + a, 16) for a, b in re.findall(r"^(\w\w) (\w\w)$", r.stdout, re.M))):
            return "no arrow: " + r.stdout
        if name == "pause_grid" and (len(dumped) != 2 or dumped[0] != dumped[1]):
            return f"the countdown ran on: {dumped}"
        if name == "oil" and dumped[:1] == [0]:
            return "no slip on oil: " + r.stdout


def run_race(track, drs):
    with tempfile.TemporaryDirectory() as tmp:
        r = emu("--headless", "--phi2", 0, "--save-file", Path(tmp) / "t.sav", "--", "race", track, *["drs"] * drs)
    if r.returncode < 0:
        return f"hung: stopped after {CPU} s of CPU"
    fin = re.findall(r"FINISH car(\d) place(\d) (\S+)s walls(\d+) bumps\d+ reverses(\d+) rescues(\d+) crashes(\d+)", r.stdout)
    lag = re.search(r"LAG (\d+)", r.stdout)
    if "0" not in [f[0] for f in fin] or not lag:
        return "the race didn't end: " + r.stdout[-300:]
    if int(lag[1]) > 3:
        return f"{lag[1]} dropped frames"
    if track == 6 and drs and "CUT" not in r.stdout:
        return "nobody took the shortcut"
    if any(int(f[5]) + int(f[6]) for f in fin):
        return f"rescues or crashes: {fin}"


def lying():
    """What lies on the road is drawn under plane 1's tiles, so it's never put where one of them is: pickups and oil, over
    many races on each track, and the gates. And oil never shuts the road: four slicks, apart, with a lane past each"""
    def lane(info, x, y):
        """The widest way past a slick, in px for a car's middle, at the worst point of the line near it"""
        n, worst = info[2000], 99
        for i in range(n):
            px, py = (int.from_bytes(info[k + 2 * i:k + 2 * i + 2], "little") for k in (0, 500))
            if math.dist((px, py), (x, y)) > 75:
                continue
            h, left, right = info[1000 + i] * math.pi / 128, info[1250 + i], info[1500 + i]
            run = best = 0
            for q in range(-left, right + 1):
                run = 0 if abs(px + q * math.cos(h) - x) < 10 and abs(py - q * math.sin(h) - y) < 10 else run + 1
                best = max(best, run)
            worst = min(worst, best)
        return worst

    def track(n):
        g = Game("")("run 40", f"poke career+{CAREER['round']} 3")
        for k in range(12):
            g(f"poke rng_x {(k * 37 + n) % 255 + 1} {k * 91 % 256}", f"poke debug_track {n}", "wait game_state 1 900", "poke state_timer 65 0")
            # Until each pickup has come up (dumped below only if it has)
            g("poke autopilot 1", "run 420", "dump oil_x 8", "dump oil_y 8", "dump oils 1", "dump pickups 24", "poke game_state 0", "run 2")
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "s.txt"
            f.write_text("\n".join(g.s) + "\n")
            r = emu("--save-file", Path(tmp) / "t.sav", "--script", f)
        if r.returncode:
            return r.stderr[-300:]
        b = bytes(int(x, 16) for x in re.findall(r"\b[0-9A-Fa-f]{2}\b", r.stdout))
        if len(b) != 12 * 41:
            return f"track {n}: {len(b)} bytes dumped"
        data = (ROOT / f"tracks/built/track{n}.bin").read_bytes()
        plane1 = data[544 + 3072:544 + 6144]
        info = data[:-768][-8570:][6528 + 2009:]
        things = [("gate", int.from_bytes(info[:2], "little") + 16, int.from_bytes(info[2:4], "little") + 4, 16, 4)] if info[4] else []
        line = data[:-768][-8570:][6528:]
        seen = 0
        for k in range(12):
            d = b[41 * k:41 * k + 41]
            at = lambda i: int.from_bytes(d[i:i + 2], "little")
            things += [("oil", at(2 * i), at(8 + 2 * i), 12, 8) for i in range(d[16])]
            slicks = [(at(2 * i), at(8 + 2 * i)) for i in range(d[16])]
            if len(slicks) != 4:
                return f"track {n}: {len(slicks)} slicks"
            for i, a in enumerate(slicks):
                if lane(line, *a) < 9:
                    return f"track {n}: {lane(line, *a)} px left past the oil at {a}"
                if any(max(abs(a[0] - b[0]), abs(a[1] - b[1])) < 128 for b in slicks[:i]):
                    return f"track {n}: oil too close together: {slicks}"
            up = [i for i in range(17, 41, 6) if d[i + 5] == 0]
            things += [("pickup", at(i), at(i + 2), 8, 8) for i in up]
            seen += len(up)
        for name, x, y, hw, hh in things:
            for row in range((y - hh) >> 3, ((y + hh - 1) >> 3) + 1):
                if any(plane1[row * 64 + ((x - hw) >> 3):row * 64 + ((x + hw - 1) >> 3) + 1]):
                    return f"track {n}: {name} at {x},{y} is under a tile"
        if seen < 24:
            return f"track {n}: only {seen} pickups seen"
    with ThreadPoolExecutor(3) as pool:
        return "; ".join(filter(None, pool.map(track, range(1, 7))))


def rounds():
    """Rivals finish sooner every six wins, and on each level"""
    def best(how):
        with tempfile.TemporaryDirectory() as tmp:
            out = emu("--headless", "--phi2", 0, "--save-file", Path(tmp) / "t.sav", "--", "race", 1, "drs", how).stdout
        return min(float(t) for t in re.findall(r"FINISH car[1-3] place\d +([\d.]+)s", out))
    with ThreadPoolExecutor(3) as pool:
        races = list(pool.map(best, ("easy", 0, 1, 2)))
        expert = best("expert")
    if not races[0] > races[1] > races[2] > races[3] or not races[1] > expert:
        return f"best races {races}"


def keeping(out):
    """The rivals' power on the grid: more for each step of the garage (half on EASY), or for every six wins if that's more,
    by a share that depends on the track"""
    def grid(track, level, ups, rounds):
        g = Game(out)("run 40", f"poke saved+3 {1 + 16 * (level & 15)}", f"poke career+{CAREER['up']} {' '.join(map(str, ups))}", f"poke career+{CAREER['round']} {rounds}")
        g(f"poke debug_track {track}").state(COUNTDOWN, 900)("run 2", *[f"dump racers+40+{c}*sizeof(racers)//4 2" for c in (1, 2, 3)])
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "s.txt"
            f.write_text("\n".join(g.s) + "\n")
            r = emu("--save-file", Path(tmp) / "t.sav", "--script", f)
        b = [int(x, 16) for x in re.findall(r"\b[0-9A-Fa-f]{2}\b", r.stdout)]
        return [b[i] + 256 * b[i + 1] for i in (0, 2, 4)] if len(b) == 6 else r.stderr[-200:]
    # track, level, garage, rounds: the steps they should be tuned by
    want = {(1, 0, (0, 0, 0, 0), 0): 6, (1, 0, (1, 0, 2, 0), 0): 10, (1, 0, (4, 4, 4, 4), 0): 28, (1, 0, (4, 4, 4, 4), 1): 28,
            (1, 0, (0, 0, 0, 0), 1): 18, (1, 0, (4, 4, 4, 4), 3): 30, (1, -1, (0, 0, 0, 0), 0): -9, (1, -1, (4, 4, 4, 4), 0): 2,
            (1, 1, (4, 4, 4, 4), 2): 39, (3, 0, (0, 0, 0, 0), 0): 10, (4, 0, (4, 4, 4, 4), 0): 46, (4, 1, (4, 4, 4, 4), 2): 59,
            (5, 0, (4, 4, 4, 4), 0): 22, (6, 0, (4, 4, 4, 4), 0): 22, (6, 0, (0, 0, 0, 0), 0): 0}
    with ThreadPoolExecutor(3) as pool:
        got = dict(zip(want, pool.map(lambda j: grid(*j), want)))
    bad = {j: got[j] for j, n in want.items() if got[j] != [own + 4 * (j[0] - 1) + 2 * n for own in (248, 256, 262)]}
    return bad and f"power {bad}"


def landing(out):
    """The helicopter puts the car down where it was flying to, even if a rival is there by then: the picture never jumps"""
    def fly(blocked):
        g = Game(out).race()("poke no_crash 0").place(300, 50, vy=0x10000 - 620)("wait racers+55 2 120")
        for k in range(45):
            if blocked and 20 < k < 42:
                g.place(*blocked, car=1)
            g("run 1", "dump racers 8")
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "s.txt"
            f.write_text("\n".join(g.s) + "\n")
            r = emu("--save-file", Path(tmp) / "t.sav", "--script", f)
        b = bytes(int(x, 16) for x in re.findall(r"\b[0-9A-Fa-f]{2}\b", r.stdout))
        return [(int.from_bytes(b[i:i + 4], "little") >> 8, int.from_bytes(b[i + 4:i + 8], "little") >> 8) for i in range(0, len(b), 8)]
    free = fly(None)
    if len(free) != 45:
        return f"{len(free)} frames seen"
    for path in free, fly(free[40]):
        jump = max(math.dist(a, b) for a, b in zip(path, path[1:]))
        if jump > 6:
            return f"a jump of {jump:.0f} px"


def old_save(out):
    """A save from 2.0 keeps its scores and level, but not its lap records"""
    d = bytearray(b"MR" + bytes([1, 0x11]) + b"JAS\0\x34\x12\x09" + b"RPM\0\x01\x00\x01" * 5 + bytes([200, 1] * 6))
    s = 0x5A
    for b in d:
        s = ((s << 1 | s >> 7) & 0xFFFF) + b & 0xFF
    with tempfile.TemporaryDirectory() as tmp:
        sav, f = Path(tmp) / "t.sav", Path(tmp) / "s.txt"
        # One run to see how the emulator keeps a file; then ours in its place
        g = Game(out)("run 40").tap("s").tap("d").tap("space", 0).state(COUNTDOWN)("run 5")
        f.write_text("\n".join(g.s) + "\n")
        emu("--save-file", sav, "--script", f)
        raw = sav.read_bytes()
        at = raw.find(b"MR" + b"\x02")
        if at < 0:
            return "no save found"
        sav.write_bytes(raw[:at] + bytes(d) + bytes([s]) + raw[at + 59:])
        g = Game(out)("run 40", "peek saved+2 2 17 74 65 83 0 52 18 9", f"peek saved+{RECORDS} " + " ".join("0" * 12))
        f.write_text("\n".join(g.s) + "\n")
        r = emu("--save-file", sav, "--script", f)
        return r.returncode and (r.stdout + r.stderr)[-300:]


def level(out):
    """The level is chosen on the title, and there again the next time the game is started, with the track reached. (Both are in
    one byte of the save: the track, and 16 times the level.)"""
    first, second = Game(out), Game(out)
    first("run 40", "peek saved+3 1").tap("s").tap("d")("peek saved+3 17").shot("expert").tap("a").tap("a")("peek saved+3 241").shot("easy")
    first.tap("space", 0).state(COUNTDOWN)("run 5")
    second("run 40", "peek saved+3 241")
    with tempfile.TemporaryDirectory() as tmp:
        for g in first, second:
            f = Path(tmp) / "s.txt"
            f.write_text("\n".join(g.s) + "\n")
            r = emu("--save-file", Path(tmp) / "t.sav", "--script", f)
            if r.returncode:
                return r.stderr[-300:]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*")
    ap.add_argument("--out")
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args()
    jobs = {**{f"race{n}": lambda n=n: run_race(n, n % 2 == 0) for n in (6, 4, 2, 5, 3, 1)}}
    jobs["rounds"] = rounds
    jobs["lying"] = lying
    out = Path(a.out or tempfile.mkdtemp())
    out.mkdir(parents=True, exist_ok=True)
    jobs["level"] = lambda: level(out)
    jobs["keeping"] = lambda: keeping(out)
    jobs["landing"] = lambda: landing(out)
    jobs["old_save"] = lambda: old_save(out)
    jobs["leave"] = lambda: leave(out)
    jobs["garage"] = lambda: garage(out)
    jobs.update({n: lambda n=n: run_script(n, out) for n in TESTS})
    if a.list:
        return print(*jobs, sep="\n")
    names, t0, bad = a.names or list(jobs), time.time(), 0

    def go(n):
        try:
            return jobs[n]()
        except subprocess.TimeoutExpired:
            return "timed out"
    with ThreadPoolExecutor(6) as pool:
        for n, err in zip(names, pool.map(go, names)):
            print(f"{'FAIL' if err else 'ok  '} {n}{': ' + err if err else ''}")
            bad += bool(err)
    print(f"{len(names) - bad} of {len(names)} passed in {time.time() - t0:.0f} s; pictures in {out}")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
