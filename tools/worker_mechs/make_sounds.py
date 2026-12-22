#!/usr/bin/env python3
"""The worker machines' sounds: real CC0 recordings from Freesound, cut, pitched to each machine's weight and layered with a
little synthesis. 48 kHz, 16 bit, mono.

    python3 make_sounds.py <recordings folder> <out folder>

Missing recordings are downloaded (free previews); needs numpy and ffmpeg. Writes <out>/<Cue>/<n>.wav and <out>/cues.json
(what each cue is), which wire.py turns into data/defs/SoundCues/WorkerMechs.json.
"""
import json
import subprocess
import sys
import urllib.request
import wave
from pathlib import Path

import numpy as np

SR = 48000
# What each recording is: Freesound id -> uploader's id. All CC0 (public domain).
SOURCES = {
    813053: 8698658, 813054: 8698658,  # heavy robot footsteps
    682150: 10938187, 584891: 13194852,  # metal clank; a big log thrown down
    707536: 14747739, 675977: 2524442,  # shovel in dirt
    221925: 2737063, 754342: 7602203,  # forklift hydraulics; a linear actuator
    131302: 2394357,  # air let out of a valve
    181635: 850742, 644245: 13422217,  # screw clamp; a steel spring trap
    453383: 612689,  # hoist chains
    256915: 1149179, 62925: 6479, 386384: 1655965,  # arc welding, a welder's hum, a torch's gas
    466716: 9835095,  # impact gun
    822427: 14007850, 614997: 11283262, 395263: 6479820, 395265: 6479820,  # garden shears, pruning shears, blade swings
    830148: 6775466, 556974: 8270369,  # dragging leaves and stones; pouring grain
    792565: 16786392, 559696: 12494256, 573797: 12922099, 213567: 1798141,  # scrubbing brushes, vacuum cleaners
    639019: 1661766, 703567: 1992775, 738786: 13230621, 799512: 14610131,  # rock drills, stones skittering, an electric drill
    875419: 9839964, 740245: 16085440, 640146: 10689518, 846905: 5343877,  # servo arm, small servo, motor running down, motor
    721812: 12024110, 348251: 4067257, 398274: 2351866, 556717: 5620304,  # hum, power down, sparks
    410364: 1196020, 337874: 4067257, 703248: 13504080, 530209: 6027544, 471190: 9938764,  # metal hits, falls, small parts
}


class Recordings:
    def __init__(self, folder):
        self.folder, self.kept = Path(folder), {}

    def __call__(self, n, start=0.0, seconds=None):
        """A recording as mono floats, peak 1, from `start` seconds after its first sound."""
        if n not in self.kept:
            p = self.folder / f"{n}_{SOURCES[n]}.mp3"
            if not p.exists():
                self.folder.mkdir(parents=True, exist_ok=True)
                with urllib.request.urlopen(f"https://cdn.freesound.org/previews/{n // 1000}/{p.stem}-hq.mp3", timeout=60) as r:
                    p.write_bytes(r.read())
            raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(p), "-t", "60", "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"], capture_output=True, check=True).stdout
            x = band(np.frombuffer(raw, np.float32).astype(float), 35)
            x /= np.abs(x).max()
            self.kept[n] = x[max(0, int(np.argmax(np.abs(x) > .05)) - 96):]
        x = self.kept[n][int(start * SR):]
        return x[:int(seconds * SR)] if seconds else x

    def blows(self, n, seconds, count, lo=300):
        """The `count` loudest separate events of a recording, each from just before its front."""
        x = self(n)
        k = 480
        y = band(x, lo)
        e = np.sqrt(np.add.reduceat(y * y, np.arange(0, len(y), k)) / k)
        rise = e - np.concatenate([[0], e[:-1]])
        out = []
        for i in np.argsort(-rise):
            if all(abs(i * k - j) > seconds * SR * .9 for j in out) and i * k + .4 * seconds * SR < len(x):
                out.append(i * k)
            if len(out) == count:
                break
        out += [out[0]] * (count - len(out))
        return [fade(np.pad(x[max(0, j - 700):j + int(seconds * SR)], (0, 10)), .003, seconds * .4) for j in out]


rec = None


def band(x, lo=0, hi=0):
    f = np.fft.rfftfreq(len(x), 1 / SR) + 1e-9
    h = np.ones(len(f))
    if lo:
        h /= np.sqrt(1 + (lo / f) ** 6)
    if hi:
        h /= np.sqrt(1 + (f / hi) ** 6)
    return np.fft.irfft(np.fft.rfft(x) * h, len(x))


def speed(x, k):
    """Played k times as fast; k may be a curve, one value for each sample that comes out."""
    at = np.arange(int((len(x) - 2) / k)) * k if np.isscalar(k) else np.cumsum(k)
    at = at[at < len(x) - 2]
    return np.interp(at, np.arange(len(x)), x)


def peak(x):
    return x / (np.abs(x).max() + 1e-9)


def level(x):
    return x / (np.sqrt(np.mean(x * x)) + 1e-9)


def fade(x, a=.002, b=.05):
    x = x.copy()
    i, j = min(len(x), int(a * SR) + 1), min(len(x), int(b * SR) + 1)
    x[:i] *= np.linspace(0, 1, i)
    x[-j:] *= np.linspace(1, 0, j) ** 1.5
    return x


def bed(x, n, start=0.0, blend=.3):
    """n samples of a steady recording, folded over itself where it is too short."""
    x, b = x[int(start * SR):], int(blend * SR)
    if len(x) >= n:
        return x[:n]
    w = np.sin(np.linspace(0, np.pi / 2, b))
    y = x.copy()
    y[:b] *= w
    y[-b:] *= w[::-1]
    out = np.zeros(n + len(y))
    for at in range(0, n, len(y) - b):
        out[at:at + len(y)] += y
    return out[:n]


def loop(x, seconds, start=0.0, blend=.4):
    """A steady sound whose end runs into its start."""
    n, b = int(seconds * SR), int(blend * SR)
    x = bed(x, n + b, start)
    w = np.sin(np.linspace(0, np.pi / 2, b))
    out = x[:n].copy()
    out[:b] = x[:b] * w + x[n:] * w[::-1]
    return out


def mix(seconds, *layers):
    """(sound, at seconds, gain) laid over each other."""
    out = np.zeros(int(seconds * SR))
    for x, at, g in layers:
        i = int(at * SR)
        m = min(len(x), len(out) - i)
        if m > 0:
            out[i:i + m] += x[:m] * g
    return out


def ring(seconds, hz, parts=((1, .6, 18), (2.76, .4, 26), (5.4, .25, 40), (8.9, .12, 60))):
    """A struck steel part."""
    t = np.arange(int(seconds * SR)) / SR
    return sum(a * np.sin(2 * np.pi * hz * m * t) * np.exp(-t * d) for m, a, d in parts)


def thud(seconds, hz, rng):
    t = np.arange(int(seconds * SR)) / SR
    return np.sin(2 * np.pi * np.cumsum(hz * (.7 + 1.1 * np.exp(-t * 40))) / SR) * np.exp(-t * 6.9 / seconds) + .25 * band(rng.normal(size=len(t)), 80, 900) * np.exp(-t * 30)


def tones(seconds, parts, wob=0.0, hz=1):
    n = int(seconds * SR)
    t = np.arange(n) / n
    return sum(a * np.sin(2 * np.pi * round(f * seconds) * t + wob * np.sin(2 * np.pi * round(hz * seconds) * t) + f) for f, a in parts)


# ---- what every worker has, by its weight: k is 1 for the builder, lower for heavier ----
def step(k, i, rng, heavy):
    dirt = rec.blows(707536, .3, 6)[i]
    return mix(.42, (peak(speed(rec((813053, 813054, 813053)[i], .25), 1.5 * k)), 0, .55 * heavy), (thud(.16, 78 * k, rng), 0, .8 * heavy), (peak(speed(dirt, 1.2 * k)), 0, .55),
               (ring(.25, 520 * k * (1, 1.07, .94)[i]), .004, .10), (peak(speed(rec(740245, .7, .25), 1.1 * k)), .06, .10))


def servo(k, i, rng):
    a = speed(rec(875419), (.9, 1.02, 1.15)[i] * k)
    return fade(mix(.5, (peak(fade(a[:int(.45 * SR)], .01, .12)), 0, .8), (peak(fade(speed(rec(754342, 3 + 6 * i, .5), 1.6 * k), .03, .1)), 0, .35)), .004, .1)


def idle(k, i, rng):
    s = 6.0
    return level(loop(band(speed(rec(721812), .8 * k), 45, 3000), s)) + .55 * level(loop(band(speed(rec(846905), .6 * k), 60, 2500), s, 2)) + .3 * level(loop(band(rec(573797), 500, 5000), s, 3)) \
        + .12 * level(tones(s, [(210 * k, 1), (420 * k, .5), (633 * k, .3)], .6))


def scan(k, i, rng):
    return fade(mix(.55, (peak(fade(speed(rec(740245, .75, .5), (1.2, 1.4)[i] * k), .02, .1)), 0, .6), (ring(.05, 2100 * k), .0, .25), (ring(.05, 1900 * k), .34 + .05 * i, .25)), .004, .1)


def hurt(k, i, rng):
    crack = rec((410364, 337874, 682150)[i])
    return fade(np.tanh(1.5 * mix(.7, (peak(speed(crack, 1.1 * k)), 0, .9), (ring(.6, 390 * k * (1, .9, 1.13)[i]), 0, .35), (peak(rec(556717, .15 + .2 * i, .3)), .05, .30), (servo(k * 1.3, i, rng), .10, .3))), .0005, .2)


def stagger(k, i, rng):
    return fade(np.tanh(1.4 * mix(1.2, (peak(speed(rec((337874, 682150)[i]), .75 * k)), 0, .9), (thud(.4, 64 * k, rng), 0, .8), (peak(rec(471190)), .22, .35), (servo(k * .75, i, rng), .2, .55), (servo(k * .9, 1 - i, rng), .6, .4))), .0005, .3)


def stunned(k, i, rng):
    s = 4.0
    n = int(s * SR)
    gate = np.zeros(n)
    at = 0
    while at < n - 9000:
        m = int(rng.uniform(.01, .09) * SR)
        gate[at:at + m] = rng.uniform(.4, 1)
        at += m + int(rng.uniform(.02, .5) * SR)
    gate = np.convolve(gate, np.ones(90) / 90, "same")
    return .6 * level(loop(band(rec(398274), 700), s)) * gate * 2 + .35 * level(tones(s, [(100, 1), (200, .7), (300, .5), (500, .35), (700, .2)], .3))


def reboot(k, i, rng):
    x = rec(640146)[:int(1.6 * SR)][::-1]
    return fade(mix(1.4, (peak(fade(speed(x, 1.3 * k), .1, .15)), 0, .7), (ring(.06, 1500 * k), .15, .35), (ring(.06, 2000 * k), .95, .35), (servo(k, i, rng), .85, .55)), .02, .2)


def alert(k, i, rng):
    return fade(mix(.6, (ring(.09, 1250 * k, ((1, .8, 30), (3.01, .2, 40))), 0, .5), (ring(.09, 1700 * k, ((1, .8, 30), (3.01, .2, 40))), .11 + .02 * i, .5), (servo(k * 1.25, i, rng), .1, .6)), .001, .12)


def death(k, i, rng):
    motor = bed(rec(846905), int(3.0 * SR), 2)
    n = int(1.6 * SR)
    down = speed(motor, np.linspace(1.5 * k, .25 * k, n))
    down = level(down) * np.linspace(1, .1, len(down)) * .2
    heavy = min(1.0, .8 / k)
    return fade(np.tanh(1.3 * mix(2.6, (down, 0, 1), (peak(rec(398274, .4, .5)), 0, .5), (peak(speed(rec(348251), k)), .05, .5), (peak(speed(rec(703248), .8 * k)), .78, .9 * heavy), (thud(.6, 55 * k, rng), .78, 1.0 * heavy),
                                  (peak(rec(530209)), .95, .3), (peak(rec(471190)), 1.35 + .2 * i, .35), (peak(rec(556717, .1, .5)), 1.6, .25))), .001, .6)


# ---- the work itself ----
def lift(k, i, rng):
    pump = level(bed(rec(221925), int(1.35 * SR), (17.5, 20.5)[i])) * .2
    rise = band(speed(pump, np.linspace(.9, 1.25, int(1.05 * SR))), 90)
    return fade(mix(1.7, (peak(fade(speed(rec(644245, 0, .4), .8), .001, .2)), .02, .5), (peak(rec.blows(584891, .5, 2, 60)[i]), .04, .7), (fade(peak(rise), .06, .15), .16, .75), (peak(rec(131302, .1, .4)), 1.18, .35), (ring(.3, 260), 1.22, .15)), .002, .2)


def lower(k, i, rng):
    air = band(speed(level(bed(rec(221925), int(1.1 * SR), (24, 26)[i])), np.linspace(1.15, .75, int(.8 * SR))), 90)
    return fade(mix(1.6, (fade(peak(air), .05, .1), 0, .55), (peak(speed(rec(131302), .9)), .05, .4), (peak(rec.blows(584891, .7, 3, 60)[i]), .82, 1.0), (thud(.4, 62, rng), .82, .7), (peak(speed(rec(682150), .8)), .84, .3), (peak(rec(453383, 6 + i, .5)), .9, .18)), .002, .3)


def nudge(k, i, rng):
    return fade(mix(.7, (peak(rec.blows(584891, .5, 5, 60)[i + 2]), 0, .9), (ring(.4, 330 * (1, 1.12, .9)[i]), 0, .25), (peak(rec(453383, 8 + i, .4)), .03, .2)), .001, .25)


def weld(k, i, rng):
    n = int(.95 * SR)
    arc = band(rec(256915), 350, 12000)
    e = np.convolve(np.abs(arc), np.ones(4800) / 4800, "same")
    at = int(np.argmax(e[:-n - 9600]))
    fry = level(bed(arc[max(0, at - 9600 + 7000 * i):], n))
    snap = np.exp(-np.arange(n) / SR * 40)
    crackle = np.repeat(rng.random(n // 160 + 1) ** 5, 160)[:n]
    noise = level(band(rng.normal(size=n), 1500, 11000)) * np.convolve(crackle, np.ones(80) / 80, "same") * 2
    hum = level(bed(band(rec(62925), 60, 1600), n))
    return fade(np.tanh(.35 * (.8 * fry + .8 * noise + .35 * hum) * (1 + 1.6 * snap)), .002, .06)


def drive(k, i, rng):
    x = rec(466716, .05 + .1 * i, .55)
    return fade(mix(.65, (peak(fade(x, .004, .08)), 0, .9), (ring(.2, 720), .5, .25)), .002, .1)


def clang(k, i, rng):
    return fade(mix(.8, (peak(rec(682150)), 0, .8), (ring(.8, (410, 455)[i]), 0, .4)), .0005, .3)


def turret(k, i, rng):
    return fade(mix(.45, (peak(fade(speed(rec(740245, .7, .5), 1.3), .01, .08)), 0, .6), (peak(speed(rec(181635, .0, .3), 1.2)), .30, .5)), .003, .08)


def cut(k, i, rng):
    stalks = rec.blows(830148, .4, 4, 1200)[i]
    snip = rec.blows(614997, .3, 6, 1500)[i]
    return fade(mix(.62, (peak(rec((395263, 395265, 395263, 395265)[i])), 0, .55), (peak(speed(stalks, 1.25)), .07, .8), (peak(speed(snip, 1.0 + .08 * i)), .08, .5), (ring(.35, 1900 + 140 * i, ((1, .5, 14), (2.7, .3, 22))), .08, .10)), .002, .18)


def sow(k, i, rng):
    dig = rec.blows(675977, .35, 3)[i]
    return fade(mix(.95, (peak(speed(rec(131302, .1, .15), 1.5)), 0, .35), (peak(dig), .05, .9), (thud(.12, 95, rng), .05, .6), (peak(fade(speed(rec(556974, 1 + i, .5), 1.1), .03, .3)), .16, .28), (peak(fade(speed(rec(740245, .7, .3), 1.2), .02, .1)), .5, .2)), .002, .2)


def brushes(k, i, rng):
    """Exactly one Work clip long (3 s) with its last tenth over the next one's first."""
    n = int(3.1 * SR)
    t = np.arange(n) / SR
    swing = .65 + .35 * np.abs(np.sin(np.pi * t / 1.5))
    bristle = level(bed(band(rec(792565), 900, 12000), n, 2 + 5 * i))
    scrub = level(bed(band(rec(559696), 250, 9000), n, 1.2))
    motor = level(bed(speed(rec(573797, 1.5, 9), 1.35), n, 1 + 2 * i))
    grit = np.zeros(n)
    for j in rng.integers(0, n - 700, 46):
        grit[j:j + 500] += band(rng.normal(size=500), 2500, 9000) * np.exp(-np.arange(500) / 60) * rng.uniform(.2, 1)
    x = .5 * bristle * swing + .45 * scrub * swing + .75 * motor + 1.2 * level(grit) * .3
    b = int(.1 * SR)
    x[:b] *= np.sin(np.linspace(0, np.pi / 2, b))
    x[-b:] *= np.cos(np.linspace(0, np.pi / 2, b))
    return x


def bore(k, i, rng):
    """One claw's drill: spins up, bites, grinds under load, lets go."""
    n = int(1.35 * SR)
    t = np.arange(n) / SR
    load = np.clip((t - .10) / .06, 0, 1) * np.clip((1.12 - t) / .10, 0, 1)
    rock = level(bed(band(rec(639019), 70, 9000), n, 8 + 11 * i))
    bit = level(bed(band(rec(703567), 60, 8000), n, 1.3 + .8 * i))
    whirr = level(speed(bed(rec(799512, 13), 3 * n), .55 - .12 * load + .03 * np.sin(2 * np.pi * 9 * t))[:n])
    chips = np.zeros(n)
    for j in rng.integers(int(.15 * SR), n - 3000, 26):
        chips[j:j + 2400] += band(rng.normal(size=2400), 600, 6000) * np.exp(-np.arange(2400) / 260) * rng.uniform(.2, 1)
    return fade(np.tanh(.3 * ((.9 * rock + .6 * bit) * load + .45 * whirr * (1 - .4 * load) + .5 * level(chips))) + .5 * mix(1.35, (thud(.3, 60, rng), .10, 1)), .02, .22)


def rubble(k, i, rng):
    a, b = rec.blows(738786, 1.0, 4, 200)[i], rec.blows(738786, 1.0, 4, 200)[(i + 1) % 3]
    return fade(mix(1.3, (peak(speed(a, .72)), 0, .9), (peak(speed(b, .9)), .16, .6), (thud(.25, 70, rng), .05, .5), (thud(.2, 85, rng), .28, .35), (servo(.6, i, rng), 0, .3)), .003, .4)


# cue -> (maker, takes, loops, volume, range in metres, priority)
COMMON = {"Servo": (servo, 3, 0, .4, 35, 3), "IdleLoop": (idle, 1, 1, .32, 22, 3), "Scan": (scan, 2, 0, .3, 25, 3), "Hurt": (hurt, 3, 0, .75, 90, 2),
          "Stagger": (stagger, 2, 0, .8, 90, 2), "StunnedLoop": (stunned, 1, 1, .5, 45, 2), "Reboot": (reboot, 1, 0, .6, 50, 2), "Alert": (alert, 2, 0, .6, 70, 2), "Death": (death, 2, 0, .9, 130, 1)}
MACHINES = {
    "Machine_Hauler": (.80, 1.0, {"Lift": (lift, 2, 0, .7, 50, 2), "Lower": (lower, 2, 0, .75, 55, 2), "Nudge": (nudge, 3, 0, .6, 45, 2)}),
    "Machine_Builder": (1.0, .85, {"Weld": (weld, 3, 0, .65, 55, 2), "Drive": (drive, 3, 0, .7, 60, 2), "Clang": (clang, 2, 0, .6, 50, 2), "Turret": (turret, 2, 0, .4, 30, 3)}),
    "Machine_Farmhand": (1.18, .6, {"Cut": (cut, 4, 0, .6, 40, 2), "Sow": (sow, 3, 0, .55, 35, 2)}),
    "Machine_Sweeper": (1.55, .3, {"Brushes": (brushes, 2, 0, .5, 32, 2)}),
}
BREACHER = {"Mech_Tunneler_Bore": (bore, 3, 0, .9, 110, 1), "Mech_Tunneler_Rubble": (rubble, 3, 0, .75, 70, 2)}


def save(folder, cue, i, x, looped):
    x = band(x - x.mean(), 40)
    if looped:
        x = np.tanh(level(x) * .16 / .8) * .8
    else:  # every take of a cue as loud as the next: the loudest 80 ms goes to one level, peaks rounded off
        k = int(.08 * SR)
        s = np.concatenate([[0], np.cumsum(x * x)])
        x = np.tanh(x / (np.sqrt((s[k:] - s[:-k]).max() / k) + 1e-9) * .34)
        x = x / np.abs(x).max() * .8
    d = folder / cue
    d.mkdir(parents=True, exist_ok=True)
    with wave.open(str(d / f"{i + 1}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())


def main():
    global rec
    rec = Recordings(sys.argv[1])
    out = Path(sys.argv[2])
    cues = {}

    def make(cue, k, row, *more):
        f, takes, looped, volume, reach, priority = row
        for i in range(takes):
            rng = np.random.default_rng([len(cue), i, *cue.encode()])
            save(out, cue, i, f(k, i, rng, *more), looped)
        cues[cue] = dict(loop=bool(looped), volume=volume, range=reach, priority=priority, takes=takes)
    for name, (k, heavy, work) in MACHINES.items():
        make(f"{name}_Step", k, (step, 3, 0, .25 + .35 * heavy, 25 + 40 * heavy, 3), heavy)
        for c, row in {**COMMON, **work}.items():
            make(f"{name}_{c}", k, row)
    for c, row in BREACHER.items():
        make(c, 1.0, row)
    out.mkdir(parents=True, exist_ok=True)
    (out / "cues.json").write_text(json.dumps(cues, indent=1))
    print(len(cues), "cues,", sum(c["takes"] for c in cues.values()), "files")


if __name__ == "__main__":
    main()
