#!/usr/bin/env python3
"""Generate RP Mega Racer's sound effects: PSG streams, and PCM samples.

An effect is one or two PSG voices, each a list of steps (step_t in src/sfx.c): so many
60 Hz frames with the channel's registers set one way and its pitch sliding. The big
moments are samples instead. From Cosmic Arc II's.

The PSG's channels 0-3 are the engines' and the tyres' (src/engine.c); the effects have 4-7.

Writes:
  music/sfx.bin          the PSG streams, loaded at XRAM_SFX_DATA
  src/gen/sfx_ids.h      an id per effect, its lane and its voices' offsets
  music/pcm/<name>.wav   the samples, 22050 Hz mono, 16-bit: the build packs these (mkpcm.py),
                         so they can be edited or replaced. Existing ones are kept without --pcm.

Usage: python3 tools/gen_sfx.py [--pcm]
"""

import math
import random
import struct
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RATE = 22050

SINE, SQUARE, SAW, TRI, NOISE = range(5)
RESTART = 0x80

# The PSG's tables: levels, and the ms that a full change of volume takes.
LEVEL = [256, 204, 168, 142, 120, 102, 86, 73, 61, 50, 40, 31, 22, 14, 7, 0]
ATTACK = [2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000]
DECAY = [6, 24, 48, 72, 114, 168, 204, 240, 300, 750, 1500, 2400, 3000, 9000, 15000, 24000]


class Voice:
    """level and sustain: 0 loud to 15 silent. attack, decay, release: 0 fast to 15 slow."""

    def __init__(self, wave, level, attack=0, sustain=15, decay=8, release=3, duty=255, pan=0):
        self.regs = dict(wave=wave, level=level, attack=attack, sustain=sustain, decay=decay, release=release,
                         duty=duty, pan=pan)
        self.steps = []

    def to(self, hz, frames, end=None, new=False, **regs):
        """Hold hz for some frames, or slide to end over them. new starts a new note."""
        self.regs.update(regs)
        slide = round((end - hz) * 3 / frames) if end else 0
        self.steps.append((frames, slide, round(hz * 3), new or not self.steps, dict(self.regs)))
        return self

    def notes(self, freqs, frames):
        for f in freqs:
            self.to(f, frames, new=True)
        return self

    def louder(self, gain):
        """The same voice, its levels as near to gain times as loud as they go."""
        def level(n):
            return min(range(16), key=lambda i: abs(LEVEL[i] - LEVEL[n] * gain)) if n < 15 else 15
        v = Voice(**self.regs)
        v.steps = [(*s[:4], dict(s[4], level=level(s[4]["level"]), sustain=level(s[4]["sustain"]))) for s in self.steps]
        return v

    def stream(self):
        out = b""
        for frames, slide, freq, new, r in self.steps:
            assert 0 < frames < 128 and 0 <= freq + slide * frames < 65536 and -32768 <= slide < 32768
            out += struct.pack("<BhHBBBBB", frames | (RESTART if new else 0), slide, freq, r["duty"],
                               r["level"] << 4 | r["attack"], r["sustain"] << 4 | r["decay"],
                               r["wave"] << 4 | r["release"], (r["pan"] * 2 & 0xFE) | 1)
        return out + b"\0"

    def render(self):
        """What the PSG makes of it, near enough, at RATE."""
        rng, out, vol, phase, state = random.Random(1), [], 0.0, 0.0, "a"
        spf = RATE // 60
        tail = (0, 0, self.steps[-1][2], False, dict(self.steps[-1][4]))
        for frames, slide, freq, new, r in self.steps + [tail]:
            if new:
                state = "a"
            if frames == 0:
                state, frames = "r", DECAY[r["release"]] * 60 // 1000 + 1
            top, low, w, d = LEVEL[r["level"]], LEVEL[r["sustain"]], r["wave"], r["duty"] / 256
            up, down = 256000 / ATTACK[r["attack"]] / RATE, 256000 / DECAY[r["decay" if state != "r" else "release"]] / RATE
            for k in range(frames * spf):
                phase = (phase + (freq + slide * (k // spf)) / 3 / RATE) % 1
                if w == NOISE:
                    s = rng.uniform(-1, 1) if phase <= d else -1
                elif w == SQUARE:
                    s = 1 if phase <= d else -1
                elif w == SAW:
                    s = 1 - 2 * phase if phase <= d else -1
                elif abs(phase - 0.5) > d / 2:
                    s = -1
                else:
                    s = -math.cos(2 * math.pi * phase) if w == SINE else 1 - 4 * abs(phase - 0.5)
                out.append(s * vol / 256)
                if state == "a":
                    vol += up
                    if vol >= top:
                        vol, state = top, "d"
                else:
                    vol = max(vol - down, low if state == "d" else 0)
        return out


def add(*parts):
    """Lists of samples together, the shorter ones ending early."""
    out = [0.0] * max(map(len, parts))
    for p in parts:
        for i, v in enumerate(p):
            out[i] += v
    return out


def loudness(x):
    """The RMS of the loudest 50 ms."""
    n, best = RATE // 20, 0
    x = x + [0.0] * max(0, n - len(x))
    for i in range(0, len(x) - n + 1, n // 3):
        w = x[i:i + n]
        m = sum(w) / n
        best = max(best, sum((v - m) ** 2 for v in w) / n)
    return math.sqrt(best)


def matched(voices, target):
    """The voices as loud as target: between them their levels only say how they balance."""
    gain, best = 1.0, (1e9, voices)
    for _ in range(4):
        now = [v.louder(gain) for v in voices]
        got = loudness(add(*(v.render() for v in now))) * 32767 * 63 / 256
        best = min(best, (abs(got - target), now), key=lambda t: t[0])
        gain *= target / got
    return best[1]


# ---------------------------------------------------------------- the PSG's

def wrench():
    n = (587.33, 880, 1174.66)
    return (Voice(TRI, 6, sustain=12, decay=6, release=8, pan=-20).notes(n, 3),
            Voice(SQUARE, 10, sustain=14, decay=5, release=8, duty=60, pan=20).notes([f * 2 for f in n], 3))


def coin():
    return (Voice(SQUARE, 9, sustain=14, decay=6, release=7, duty=64).to(987.77, 3).to(1318.5, 10, new=True),
            Voice(SINE, 8, sustain=13, decay=7, release=7).to(1975.5, 3).to(2637, 10, new=True))


def charge():
    """A canister: the DRS filled."""
    return (Voice(SAW, 9, sustain=11, decay=8, release=8, duty=200).to(220, 14, 1100),
            Voice(SINE, 8, sustain=12, decay=8, release=8).to(440, 14, 2200))


def beep():
    return (Voice(SQUARE, 7, sustain=9, decay=8, release=6, duty=120).to(440, 12),
            Voice(SINE, 6, sustain=8, decay=8, release=6).to(440, 12))


def go():
    return (Voice(SQUARE, 6, sustain=8, decay=9, release=8, duty=120).to(880, 34),
            Voice(SINE, 5, sustain=8, decay=9, release=8).to(1318.5, 34))


def lap():
    n = (783.99, 1046.5)
    return (Voice(TRI, 5, sustain=11, decay=7, release=9).notes(n, 6),
            Voice(SINE, 8, sustain=13, decay=7, release=9).notes([f * 2 for f in n], 6))


def final():
    """The bell for the last lap."""
    a, b = Voice(SINE, 4, sustain=13, decay=9, release=9), Voice(SINE, 7, sustain=14, decay=8, release=9)
    for _ in range(3):
        a.to(1244.5, 9, new=True)
        b.to(3351, 9, new=True)
    return a, b


def move():
    return Voice(SINE, 8, sustain=13, decay=2, release=2).to(740, 2),


def buy():
    n = (392, 523.25, 659.25, 783.99)
    return (Voice(SQUARE, 8, sustain=12, decay=6, release=7, duty=90).notes(n, 4),
            Voice(TRI, 6, sustain=11, decay=6, release=7).notes([f * 2 for f in n], 4))


def deny():
    return (Voice(SQUARE, 9, sustain=12, decay=6, release=3, duty=110).to(155, 5).to(117, 8, new=True),
            Voice(SAW, 11, sustain=13, decay=6, release=3).to(156.5, 5).to(118.5, 8, new=True))


def bump():
    """Car on car."""
    return (Voice(TRI, 3, sustain=14, decay=5, release=6).to(210, 5, 90),
            Voice(NOISE, 8, sustain=15, decay=4, release=4).to(500, 4))


def wall():
    """Metal on the barrier."""
    return (Voice(NOISE, 6, sustain=14, decay=6, release=6).to(500, 8),
            Voice(SQUARE, 8, sustain=14, decay=6, release=6, duty=100).to(170, 8, 70))


def spin():
    """Oil: a wobble that slides away."""
    v = Voice(SINE, 5, sustain=9, decay=9, release=8)
    for k in range(4):
        v.to(900 - 150 * k, 4, 620 - 120 * k).to(620 - 120 * k, 3, 760 - 150 * k)
    return v, Voice(NOISE, 10, attack=4, sustain=13, decay=9, release=8).to(500, 28)


def boost():
    """A pad: a whoosh, rising."""
    return (Voice(SAW, 7, attack=3, sustain=10, decay=9, release=9, duty=180).to(160, 20, 760),
            Voice(NOISE, 9, attack=7, sustain=12, decay=9, release=9).to(500, 22))


def drs():
    return (Voice(SAW, 6, attack=4, sustain=9, decay=9, release=10, duty=220).to(110, 30, 520),
            Voice(NOISE, 8, attack=8, sustain=11, decay=9, release=10).to(500, 34))


def gate():
    return (Voice(SQUARE, 9, sustain=12, decay=7, release=5, duty=60).to(120, 5).to(90, 5, new=True).to(120, 5, new=True),
            Voice(NOISE, 11, sustain=14, decay=6, release=5).to(500, 15))


# The lanes: two PSG voices each, and one lane's effects cut off no other's. Each effect with its loudness.
PSG = [
    ("CHIME", ((wrench, 2600), (coin, 2400), (charge, 2300), (beep, 2600), (go, 3000), (lap, 2300), (final, 2900), (move, 1100), (buy, 2600), (deny, 1900))),
    ("HIT", ((bump, 2300), (wall, 2500), (spin, 2300), (boost, 2300), (drs, 2500), (gate, 1300))),
]


# ---------------------------------------------------------------- samples

def sweep(a, b, n, curve=1.0):
    """The phase of a tone going from a to b Hz over n samples."""
    out, p = [], 0.0
    for i in range(n):
        p += 2 * math.pi * a * (b / a) ** ((i / n) ** curve) / RATE
        out.append(p)
    return out


def lowpass(x, a, b):
    """Two poles, the cutoff going from a to b Hz."""
    out, p, q = [], 0.0, 0.0
    for i, v in enumerate(x):
        g = 1 - math.exp(-2 * math.pi * a * (b / a) ** (i / len(x)) / RATE)
        p += g * (v - p)
        q += g * (p - q)
        out.append(q)
    return out


def noise(n, seed):
    r = random.Random(seed)
    return [r.gauss(0, 1) for _ in range(n)]


def fall(i, tau):
    return math.exp(-i / RATE / tau)


def blast(secs, f0, f1, c0, c1, tau, seed):
    """An explosion: noise that darkens as it dies, over a falling thump."""
    n = int(secs * RATE)
    body = [v * fall(i, tau) / math.sqrt(c0 * (c1 / c0) ** (i / n)) for i, v in enumerate(lowpass(noise(n, seed), c0, c1))]
    top = max(map(abs, body))
    thump, crack = sweep(f0, f1, n, 0.5), noise(n, seed + 1)
    return [math.tanh(1.5 * (body[i] / top + 0.8 * math.sin(thump[i]) * fall(i, tau * 1.1) + 0.15 * crack[i] * fall(i, 0.012)))
            for i in range(n)]


def after(secs, gain, x):
    return [0.0] * int(secs * RATE) + [gain * v for v in x]


def crash():
    """A blast, and the bits coming down."""
    x = blast(1.25, 190, 30, 6000, 150, 0.3, 11)
    r = random.Random(5)
    bits = [0.0] * len(x)
    for _ in range(14):
        at, hz, g = int(r.uniform(0.18, 0.95) * RATE), r.uniform(900, 3200), r.uniform(0.05, 0.16)
        for i in range(min(1800, len(x) - at)):
            bits[at + i] += g * fall(i, 0.018) * math.sin(2 * math.pi * hz * i / RATE) * math.sin(3.7 * math.pi * hz * i / RATE)
    return add(x, bits)


def chopper():
    """The helicopter comes, and goes."""
    n, out = int(1.7 * RATE), []
    air = lowpass(noise(n, 8), 900, 900)
    top = max(map(abs, air))
    for i in range(n):
        t = i / RATE
        beat = (t * 13) % 1
        near = math.sin(math.pi * min(1, t / 1.7)) ** 0.7
        out.append(near * (air[i] / top * math.exp(-beat * 5) + 0.5 * math.sin(2 * math.pi * 52 * t) * math.exp(-beat * 7) + 0.10 * math.sin(2 * math.pi * 640 * t)))
    return out


def cheer():
    """The crowd."""
    n = int(2.4 * RATE)
    a, b = lowpass(noise(n, 3), 1500, 1200), lowpass(noise(n, 4), 500, 500)
    r, w = random.Random(2), [0.0] * n
    for _ in range(9):
        at, hz = int(r.uniform(0.1, 1.5) * RATE), r.uniform(1500, 2300)
        p = 0.0
        for i in range(min(7000, n - at)):
            p += 2 * math.pi * hz * (1 + 0.25 * math.sin(math.pi * i / 7000)) / RATE
            w[at + i] += 0.05 * math.sin(math.pi * min(1, i / 7000)) * math.sin(p)
    env = [min(1, i / (0.35 * RATE)) * min(1, (n - i) / (1.2 * RATE)) for i in range(n)]
    m = max(map(abs, a))
    return [env[i] * ((a[i] - b[i] * 0.6) / m * (1 + 0.25 * math.sin(i / RATE * 31)) + w[i]) for i in range(n)]


# In mkpcm.py's order (CMakeLists.txt); each with its loudness.
PCM = {"crash": (crash, 5600), "chopper": (chopper, 3000), "cheer": (cheer, 3000)}


def save(path, x):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", round(max(-1, min(1, v)) * 32767)) for v in x))


def main():
    blob, rows = b"", []
    for lane, effects in PSG:
        for fn, target in effects:
            at = []
            for v in matched(fn(), target):
                at.append(len(blob))
                blob += v.stream()
            rows.append((fn.__name__.upper(), lane, at))
    (ROOT / "music" / "sfx.bin").write_bytes(blob)

    for name, (fn, target) in PCM.items():
        path = ROOT / "music" / "pcm" / f"{name}.wav"
        if path.exists() and "--pcm" not in sys.argv:
            continue
        x = fn()
        n, gain = int(0.05 * RATE), target / loudness(x) / 32767
        save(path, [v * gain * min(1, (len(x) - i) / n) for i, v in enumerate(x)])  # to silence, without a click

    h = ["/* Generated by tools/gen_sfx.py: do not edit by hand. */", "#ifndef SFX_IDS_H", "#define SFX_IDS_H", "",
         "enum {", "    /* On the PSG */"]
    h += [f"    SFX_{name}," for name, _, _ in rows]
    h += ["    /* Samples, in the order of pcm.bin (CMakeLists.txt) */", "    SFX_PCM,"]
    h += [f"    SFX_{name.upper()}{' = SFX_PCM' if i == 0 else ''}," for i, name in enumerate(PCM)]
    h += ["    SFX_COUNT", "};", "", f"#define SFX_BLOB_SIZE {len(blob)}", "", "/* Two PSG voices each */", "enum {"]
    h += [f"    LANE_{lane}," for lane, _ in PSG]
    h += ["    LANE_COUNT", "};", "", "#ifdef SFX_TABLES", "#define SFX_NO_VOICE 0xFFFF", "static const struct {",
          "    uint8_t lane;", "    uint16_t voice[2]; /* offsets in the blob */", "} sfx_table[SFX_PCM] = {"]
    h += [f"    {{LANE_{lane}, {{{at[0]}, {at[1] if len(at) > 1 else 'SFX_NO_VOICE'}}}}}, /* {name} */"
          for name, lane, at in rows]
    h += ["};", "#endif", "", "#endif /* SFX_IDS_H */", ""]
    (ROOT / "src" / "gen" / "sfx_ids.h").write_text("\n".join(h))
    print(f"{len(rows)} PSG effects, {len(blob)} bytes; {len(PCM)} samples")


if __name__ == "__main__":
    main()
