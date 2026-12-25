#!/usr/bin/env python3
"""Makes every race's voice (docs/design/voices.md) into game/Content/Rim3D/Sounds/cues/Voice_<Race>_<F|M>_<Kind>/<n>.wav, and the
Guess's into Guess_<Kind>/, from free recordings of real people and animals.

  python tools/sounds/voices.py --raw FOLDER            fetch what FOLDER lacks, make everything, rewrite cues and credits
  python tools/sounds/voices.py --raw FOLDER --only WolfKin,Guess

The rules are data: data/defs/Voices/Voices.json (`make`) says how each race differs from a human, assets/sound_voices.json which
recordings there are. A lineage without a Voices def is not made here: the game gives it the human voice at its own size.
The sounds are in Git; run this only to change them. Needs ffmpeg, numpy and scipy. Same input, same files.
"""
import argparse, hashlib, json, shutil, subprocess, sys, urllib.request, wave
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from scipy.signal import butter, fftconvolve, lfilter, resample, resample_poly, sosfiltfilt

ROOT = Path(__file__).resolve().parents[2]
LIST = ROOT / "assets" / "sound_voices.json"
RULES = ROOT / "data" / "defs" / "Voices" / "Voices.json"
LINEAGES = ROOT / "data" / "defs" / "Lineages" / "Lineages.json"
CUES = ROOT / "data" / "defs" / "SoundCues" / "Voices.json"
SOUNDS = ROOT / "game" / "Content" / "Rim3D" / "Sounds"
RATE = 32000  # worked at
OUT = 24000  # written at: warm() leaves nothing worth keeping above 10 kHz
HEAD = "== The races' voices (made by tools/sounds/voices.py from assets/sound_voices.json) =="
SEX = {"F": "female", "M": "male"}
# kind: how many takes, longest seconds, loudness (dB of its loudest third: a light blow is quieter than a killing one)
KINDS = {"Hurt": (5, 1.0, -14.0), "Pain": (4, 1.9, -12.5), "Death": (4, 3.0, -13.0), "Downed": (3, 2.8, -16.5), "Anger": (3, 2.2, -12.5),
         "Fear": (3, 1.7, -14.5), "Attack": (3, 0.8, -17.0), "Strong": (3, 1.2, -14.5), "Vicious": (3, 1.9, -12.0), "Block": (3, 0.7, -17.5),
         "Plead": ({"F": 5, "M": 3}, 2.6, -16.0), "Last": (3, 1.6, -18.0),
         "Strain": (3, 2.5, -15.5), "Relief": (3, 2.2, -19.5)}
EGGS = {"Strain", "Relief"}  # only for the women of a voice with `eggs`
# what the game needs to know of each kind of cry
CUE = {"Hurt": {"label": "grunts at a hit", "volume": 0.75, "range": 80, "near": 2, "priority": 1, "chance": 0.5, "minDamage": 3, "cooldown": 5},
       "Pain": {"label": "cries out at a bad hit", "volume": 0.85, "range": 140, "near": 2.5, "priority": 1, "chance": 0.8, "minDamage": 3, "cooldown": 3},
       "Death": {"label": "dies", "volume": 0.9, "range": 250, "near": 3, "priority": 0},
       "Downed": {"label": "lies hurt and moans", "volume": 0.6, "range": 60, "near": 2, "priority": 1, "every": [6, 14]},
       "Anger": {"label": "shouts in anger", "volume": 0.85, "range": 160, "near": 3, "priority": 1, "chance": 0.5, "cooldown": 12},
       "Fear": {"label": "gasps in fear", "volume": 0.7, "range": 70, "near": 2, "priority": 1, "chance": 0.6, "cooldown": 8},
       "Attack": {"label": "grunts at a blow", "volume": 0.55, "range": 40, "near": 1.5, "priority": 2, "chance": 0.333, "cooldown": 10},
       "Strong": {"label": "strains at a heavy blow", "volume": 0.7, "range": 65, "near": 2, "priority": 1, "chance": 0.333, "cooldown": 10},
       "Vicious": {"label": "roars at a crushing blow", "volume": 0.9, "range": 140, "near": 3, "priority": 1, "chance": 0.333, "cooldown": 10},
       "Block": {"label": "grunts behind a guard or a shove", "volume": 0.55, "range": 40, "near": 1.5, "priority": 2, "chance": 0.333, "cooldown": 10},
       "Plead": {"label": "pleads and sobs", "volume": 0.65, "range": 50, "near": 2, "priority": 1},
       "Last": {"label": "chokes on the last breath", "volume": 0.55, "range": 35, "near": 1.5, "priority": 1},
       "Strain": {"label": "presses as if lifting something heavy", "volume": 0.6, "range": 40, "near": 1.5, "priority": 1},
       "Relief": {"label": "breathes out, relieved", "volume": 0.5, "range": 25, "near": 1.5, "priority": 1}}
ANIMAL = {"Attack": "Effort", "Strong": "Effort", "Vicious": "Anger", "Block": "Hurt", "Plead": "Fear", "Last": "Downed", "Strain": "Effort", "Relief": "Downed"}  # what the animal does meanwhile
QUIET_ANIMAL = {"Attack": 0.7, "Block": 0.7, "Plead": 0.2, "Last": 0.2, "Strain": 0.2, "Relief": 0.12}  # how much of the animal is left: begging is the person's
HZ = {"F": 480, "M": 240}
GUESS = {"Idle": ({"label": "the Guess, to itself", "volume": 0.55, "range": 45, "near": 2.5, "priority": 1}, 5, 5.0, -19.0),
         "Hurt": ({"label": "the Guess is hit", "volume": 0.8, "range": 90, "near": 3, "priority": 1}, 5, 0.9, -13.0),
         "Pain": ({"label": "the Guess is badly hit", "volume": 0.9, "range": 160, "near": 3, "priority": 1}, 4, 1.7, -12.5),
         "Death": ({"label": "the Guess hangs up", "volume": 0.95, "range": 250, "near": 4, "priority": 0}, 3, 4.2, -13.5),
         "Effort": ({"label": "the Guess swings", "volume": 0.7, "range": 60, "near": 2.5, "priority": 1}, 4, 0.8, -13.5),
         "Strong": ({"label": "the Guess swings hard", "volume": 0.8, "range": 90, "near": 3, "priority": 1}, 3, 1.2, -13.0),
         "Vicious": ({"label": "the Guess strikes to kill", "volume": 0.95, "range": 160, "near": 3.5, "priority": 1}, 3, 1.9, -12.0),
         "Block": ({"label": "the Guess holds a blow off", "volume": 0.7, "range": 60, "near": 2.5, "priority": 1}, 3, 0.7, -15.0),
         "Anger": ({"label": "the Guess has heard you", "volume": 0.95, "range": 250, "near": 4, "priority": 0}, 3, 2.6, -12.5),
         "Fear": ({"label": "the Guess copies someone afraid", "volume": 0.75, "range": 90, "near": 3, "priority": 1}, 3, 1.8, -14.0)}


def seed(*what):
    return int.from_bytes(hashlib.sha256("|".join(map(str, what)).encode()).digest()[:8], "little")


def load_rules():
    raw = {d["defName"]: d for d in json.loads(RULES.read_text(encoding="utf-8"))}
    lineages = {d["defName"]: d for d in json.loads(LINEAGES.read_text(encoding="utf-8")) if not d.get("abstract")}
    base = raw["VoiceBase"]["make"]
    owner = {v: name for name, d in raw.items() for v in d.get("variants", [])}
    rules = {}
    for name, d in raw.items():
        if d.get("abstract"):
            continue
        rules[name] = {**base, **d.get("make", {}), "label": d["label"], "eggs": d.get("eggs", False), "sexes": "F" if lineages[owner.get(name, name)].get("womenOnly") else "FM"}
    return rules


def db(x):
    return 20 * np.log10(np.maximum(x, 1e-9))


def envelope(x, hz=22.0):
    b, a = butter(1, hz / (RATE / 2))
    return np.maximum(lfilter(b, a, lfilter(b, a, np.abs(x))[::-1])[::-1], 1e-6)


def band(x, lo, hi):
    if lo:
        x = sosfiltfilt(butter(3, lo, "high", fs=RATE, output="sos"), x)
    return sosfiltfilt(butter(4, hi, "low", fs=RATE, output="sos"), x) if hi and hi < RATE * 0.49 else x


def stretch(x, factor):
    """Played `factor` times slower: lower, longer, a bigger throat."""
    return resample(x, max(16, int(round(len(x) * factor))))


def read(raw, takes, take):
    """One take: mono, its rumble gone, starting on the sound and running on until it has died away by itself.
    A take of `parts` is several of them on one breath (in, hold, let go), each `gain` dB louder than the usual
    and played `higher` times faster."""
    if "parts" in take:
        out, lap = np.zeros(0), RATE // 25
        for part in take["parts"]:
            y = read(raw, takes, part)
            y = stretch(y, 1 / part.get("higher", 1.0))
            y = y[:int((part["seconds"] / part.get("higher", 1.0) + 0.12) * RATE)].copy()
            y[-lap * 2:] *= np.linspace(1, 0, lap * 2) ** 2
            y = y * 10 ** (part.get("gain", 0.0) / 20) * 0.2 / np.sqrt(np.mean(y ** 2) + 1e-12)
            y[:lap // 2] *= np.linspace(0, 1, lap // 2)
            both = min(lap, len(out))
            out = np.pad(out, (0, len(y) - both))
            out[len(out) - len(y):] += y
        return out / (np.abs(out).max() + 1e-9)
    src = take["from"]
    path = SOUNDS / "cues" / src[4:] if src.startswith("own:") else Path(raw) / (src + ".wav")
    args = ["ffmpeg", "-hide_banner", "-loglevel", "error"]
    if "start" in take:
        args += ["-ss", str(max(0, take["start"] - 0.02)), "-t", str(take["seconds"] + 0.9)]
    args += ["-i", str(path), "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"]
    x = np.frombuffer(subprocess.run(args, check=True, capture_output=True).stdout, np.float32).astype(np.float64)
    x = band(x, 60, None)
    e = db(envelope(x, 25))
    cry = min(len(x), int(take["seconds"] * RATE) + RATE // 50) if "start" in take else len(x)
    e -= e[:cry].max()
    end, quiet = cry, e[cry - 1]
    for i in range(cry, len(x), RATE // 200):  # on into the decay, until it is gone or the next sound starts
        if e[i] < quiet:
            end, quiet = i, e[i]
        if quiet < -48 or e[i] > quiet + 5:
            break
    on = np.nonzero(e[:cry] > -26)[0]
    x = x[max(0, on[0] - RATE // 60):end]
    x /= np.abs(x).max() + 1e-9
    return settle(x, quiet)


def settle(x, level):
    """A recording that was cut while it still sounded (`level` dB at its end) is let down over its last part."""
    if level > -45:
        n = int(min(len(x) * 0.45, RATE * (0.09 + 0.25 * np.clip((level + 45) / 45, 0, 1))))
        t = np.linspace(0, 1, n)
        x[-n:] *= 10 ** (-(45 + min(level, 0)) * t ** 1.4 / 20) * np.cos(t * np.pi / 2) ** 0.5
    return x


def flutter(n, hz, rng):
    """-1 to 1, wavering around `hz` as a torn voice does: no two beats alike (an even beat sounds like a machine)."""
    y = sosfiltfilt(butter(2, [hz * 0.55, hz * 1.6], "band", fs=RATE, output="sos"), rng.normal(size=n + RATE))[RATE // 2:RATE // 2 + n]
    return np.clip(y / (np.std(y) * 1.6 + 1e-12), -1, 1)


def rough(x, amount, rng):
    """Tears the voice as a strained throat does: uneven flutter, and a little overdrive beside the clean voice."""
    y = x * (1 - amount * 0.6 * (0.5 + 0.5 * flutter(len(x), 55, rng)))
    drive = 1 + 2.5 * amount
    torn = np.tanh(drive * y / (np.abs(y).max() + 1e-9) + 0.12) - np.tanh(0.12)  # lopsided, as a throat is
    torn = band(torn, 80, 5000)
    torn *= np.sqrt(np.mean(y ** 2) / (np.mean(torn ** 2) + 1e-12))
    return y * (1 - 0.7 * amount) + torn * 0.7 * amount


def airy(x, amount, rng):
    """Lays the same words whispered over it: noise through the voice's own changing shape."""
    n, hop = 1024, 256
    w = np.hanning(n)
    pad = np.pad(x, n)
    noise = rng.normal(size=len(pad))
    out = np.zeros(len(pad))
    k = np.hanning(33) / np.hanning(33).sum()
    for i in range(0, len(pad) - n, hop):
        shape = np.convolve(np.abs(np.fft.rfft(pad[i:i + n] * w)), k, "same")
        out[i:i + n] += np.fft.irfft(np.fft.rfft(noise[i:i + n] * w) / np.sqrt(n * 0.375) * shape) * w
    out = band(out[n:n + len(x)], 500, None)
    out *= np.sqrt(np.mean(x ** 2) / (np.mean(out ** 2) + 1e-12))
    return x * (1 - 0.55 * amount) + out * amount


def tilt(x, down):
    """`down` dB less at 4 kHz and above (negative: brighter), nothing below 1 kHz."""
    S = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    return np.fft.irfft(S * 10 ** (-down * np.clip(np.log2(np.maximum(f, 1) / 1000) / 2, 0, 1.5) / 20), len(x))


def beat(x, hz, depth, rng):
    return x * (1 - depth * (0.5 + 0.5 * flutter(len(x), hz, rng)))


def trill(x, hz, cents, depth, start, rng):
    """A bird's trill on a human voice: pitch and loudness flutter together, rising from `start` (0 to 1) of the cry on."""
    n = len(x)
    knots = 4 + n // 1500
    rate = hz * (1 + np.interp(np.arange(n), np.linspace(0, n, knots), rng.normal(0, 0.09, knots)))
    wave_ = np.sin(2 * np.pi * np.cumsum(rate) / RATE + rng.uniform(0, 6.28))
    wave_ = np.sign(wave_) * np.abs(wave_) ** 0.7
    grow = np.clip((np.arange(n) / n - start) / 0.18, 0, 1)
    step = 2 ** (cents * grow * wave_ / 1200)
    at = np.cumsum(step)
    y = np.interp(at * (n - 1) / at[-1], np.arange(n), x)
    return y * (1 - depth * grow * (0.5 - 0.5 * wave_))


def blend(voice, animal, gain):
    """The animal under the voice: it starts with it, swells with it, runs on a little and dies away."""
    n = max(len(voice), min(len(animal), int(len(voice) * 1.35)))
    a = animal[:n].copy()
    if len(animal) > n:
        k = int(n * 0.4)
        a[-k:] *= 10 ** (-45 * np.linspace(0, 1, k) ** 1.3 / 20)
    v, a = np.pad(voice, (0, n - len(voice))), np.pad(a, (0, n - len(a)))
    shaped = a * np.minimum((envelope(v) / envelope(a)) ** 0.5, 30)
    rms = lambda y: np.sqrt(np.mean(y ** 2) + 1e-12)
    return v / rms(v) + gain * (0.6 * shaped / rms(shaped) + 0.4 * a / rms(a))


def coloring(x):
    """How the sound is coloured, in dB over log frequency, smooth over a third of an octave."""
    S = np.abs(np.fft.rfft(x, 1 << 17)) ** 2
    f = np.fft.rfftfreq(1 << 17, 1 / RATE)
    marks = 80 * 2 ** (np.arange(0, 7.01, 1 / 6))
    return marks, np.array([10 * np.log10(S[(f > m / 2 ** (1 / 6)) & (f < m * 2 ** (1 / 6))].mean() + 1e-9) for m in marks])


def recolor(x, marks, change):
    f = np.maximum(np.fft.rfftfreq(len(x), 1 / RATE), 1)
    return np.fft.irfft(np.fft.rfft(x) * 10 ** (np.interp(np.log2(f), np.log2(marks), change) / 20), len(x))


def fill(animal, n):
    """The animal lasts as long as the voice: cut shorter, or gone over again with its joins hidden."""
    a = animal
    lap = min(len(animal) // 3, RATE // 8)
    while len(a) < n:
        up = np.sin(np.linspace(0, np.pi / 2, lap))
        a = np.concatenate([a[:-lap], a[-lap:] * up[::-1] + animal[:lap] * up, animal[lap:]])
    return a[:n]


def fuse(voice, animal, gain, own=0.2, lead=0.0, tail=0.0):
    """One throat that is both (sneed, 2026-12-24: not a panther's roar and then a human's voice): from first to last the two swell
    and fall as one, sound through the same mouth, and the animal's rasp tears the human voice itself. `own` is how much of its own
    colour the animal keeps. A snake's voice comes out of a hiss and runs out into one: `lead` and `tail` seconds of it."""
    before, after = int(lead * RATE), int(tail * RATE)
    voice = np.pad(voice, (before, after))
    n = len(voice)
    a = fill(animal[np.nonzero(envelope(animal, 25) > 0.1 * envelope(animal, 25).max())[0][0]:], n)
    rms = lambda y: np.sqrt(np.mean(y ** 2) + 1e-12)
    v, a = voice / rms(voice), a / rms(a)
    ev, ea = envelope(v, 8), envelope(a, 8)
    if before or after:  # the breath under the voice: rising into it, and left when it is gone
        breath = np.interp(np.arange(n), [0, before + 1, n - after, n - after * 0.4, n], [-34, -9, -9, -20, -60])
        ev = np.maximum(ev, ev.max() * 10 ** (breath / 20))
    together = ev ** 0.75 * np.maximum(ea, ea.max() * 0.03) ** 0.25
    a = a * np.minimum(together / (ea + 1e-4), 12)  # the animal shouts what the person shouts
    rasp = envelope(a, 70) / (envelope(a, 12) + 1e-6)
    v = v * np.minimum(together / (ev + 1e-4), 12) * (1 - 0.45 + 0.45 * np.clip(rasp, 0, 1.6))
    v, a = v / rms(v), a / rms(a)
    marks, cv = coloring(v)
    _, ca = coloring(a)
    middle = 0.5 * (cv + ca)
    v, a = recolor(v, marks, np.clip(0.6 * (middle - cv), -9, 9)), recolor(a, marks, np.clip((1 - own) * (middle - ca), -12, 12))
    return v / rms(v) + gain * a / rms(a)


def power(x, lo, hi):
    S = np.abs(np.fft.rfft(x)) ** 2
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    return 10 * np.log10(S[(f >= lo) & (f < hi)].sum() + 1e-12)


def thinness(x):
    """How far the shrill part of a sound stands over its body, in dB (a full voice is under -8)."""
    return power(x, 2500, 9000) - power(x, 120, 2000)


def warm(x, bright=-11.0):
    """Body: the chest is lifted, and the shrill part let down as far as it stands out. Smooth curves, nothing that rings."""
    S = np.fft.rfft(x)
    f = np.maximum(np.fft.rfftfreq(len(x), 1 / RATE), 1)
    octaves = np.log2(f)
    chest = 3.5 / (1 + np.exp((octaves - np.log2(420)) * 3))
    for _ in range(8):
        y = np.fft.irfft(S * 10 ** (chest / 20), len(x))
        over = thinness(y) - bright
        if over <= 0:
            break
        chest = chest - (over + 0.5) / (1 + np.exp(-(octaves - np.log2(2300)) * 4))
    chest = chest - 5 * np.clip(octaves - np.log2(7500), 0, 1)
    return np.fft.irfft(S * 10 ** (chest / 20), len(x))


def room(x, rng, wet=0.13, seconds=0.32):
    """The open air around it: a few early echoes off the ground and a short dark tail, so nothing ends in a hole."""
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    tail = rng.normal(size=n) * 10 ** (-3 * t / seconds)
    tail[:RATE // 125] = 0
    tail = band(tail, 150, 3200)
    tail *= wet / np.sqrt(np.sum(tail ** 2))
    for ms, gain in ((7, 0.16), (13, -0.09), (21, 0.07)):
        tail[int(ms * (1 + rng.uniform(-0.1, 0.1)) * RATE / 1000)] += gain
    tail[0] = 1.0
    return fftconvolve(x, tail)


def finish(x, seconds, loud):
    x = band(x, 60, None)
    limit = int(seconds * RATE)
    if len(x) > limit:  # too long: it is let go slowly, never chopped
        x = x[:limit].copy()
        k = int(limit * 0.5)
        x[-k:] *= 10 ** (-50 * np.linspace(0, 1, k) ** 1.6 / 20)
    n = RATE // 250
    x[:n] *= np.linspace(0, 1, n)
    n = min(len(x) // 3, RATE // 25)
    x[-n:] *= np.cos(np.linspace(0, np.pi / 2, n))
    h = RATE // 20
    if len(x) < 2 * h:
        x = np.pad(x, (0, 2 * h - len(x)))
    for _ in range(3):  # to its loudness; what sticks out is rounded off under -1 dB
        b = np.sqrt(np.mean(x[:len(x) // h * h].reshape(-1, h) ** 2, axis=1))
        x *= 10 ** ((loud - db(np.sort(b)[-max(1, len(b) // 3):].mean())) / 20)
        over = np.abs(x) > 0.6
        x[over] = np.sign(x[over]) * (0.6 + 0.28 * np.tanh((np.abs(x[over]) - 0.6) / 0.28))
    return x


# ---- What no sound may do (sneed, 2026-12-24: "some cut off quickly and its a little bit tinny robotic").

def faults(x, spare=0.0):
    """Why a finished sound would sound chopped, thin or like a machine; empty when it is fine (`spare`: with that much to spare)."""
    e = db(envelope(x, 60))
    e -= e.max()
    out = []
    if e[-RATE // 100:].max() > -36:
        out.append("ends at %.0f dB" % e[-RATE // 100:].max())
    step = RATE * 30 // 1000
    loud = np.nonzero(e > -22)[0][-1]
    if len(x) - loud < step or e[loud] - e[min(len(e) - 1, loud + step)] > 24:
        out.append("drops off at %.2f s" % (loud / RATE))
    if thinness(x) > -8 - 10 * spare:
        out.append("thin (%.0f dB)" % thinness(x))
    # an even beat in the loudness, 20 to 55 times a second, is a machine's; a voice's own flutter is spread out
    b = envelope(x, 160)[::RATE // 800]
    if len(b) > 200:
        b = b / np.convolve(b, np.ones(81) / 81, "same") - 1
        S = np.abs(np.fft.rfft(b[40:-40] * np.hanning(len(b) - 80), 4096)) ** 2
        f = np.fft.rfftfreq(4096, 1 / 800)
        S = S[(f > 20) & (f < 55)]
        near = np.convolve(S, np.ones(25), "same").max() / S.sum()
        depth = np.std(b[40:-40])
        if near > 0.62 - spare and depth > 0.35 - spare:
            out.append("beats evenly (%.2f, %.2f)" % (near, depth))
    return out


def choose(pool, count, rng, avoid=()):
    """`count` takes, from as many different recordings as there are."""
    order = [pool[i] for i in rng.permutation(len(pool))]
    picked, seen = [], set(avoid)
    for again in (False, True):
        for take in order:
            if len(picked) < count and take not in picked and (again or take["from"] not in seen):
                picked.append(take)
                seen.add(take["from"])
    while len(picked) < count:
        picked.append(picked[len(picked) % len(order)])
    return picked


def make_cry(raw, takes, rule, race, sex, kind, take, number, animal, again=0):
    rng = np.random.default_rng(seed(race, sex, kind, number + 100 * again))
    x = read(raw, takes, take)
    if kind in ("Plead", "Last", "Strain", "Relief"):  # little is left of the beast in one who begs or dies: a shaped sob soon sounds like laughter or a machine
        rule = {**rule, "throat": rule["throat"] ** 0.5, "pitch": rule["pitch"] ** 0.5, "rough": rule["rough"] * 0.3, "breath": min(rule["breath"] * 0.5, 0.3),
                "dark": rule["dark"] * 0.5, "growl": None}
        if "trill" in rule:
            rule["trill"] = {**rule["trill"], "depth": rule["trill"]["depth"] * 0.4, "cents": rule["trill"]["cents"] * 0.4}
    throat, pitch = rule["throat"], rule["pitch"]
    if sex == "F":  # the women of a deep-voiced race go down less far, so they still sound like women
        throat, pitch = [v if v == lift else 1 + (v - 1) * rule["womenShare"] for v, lift in ((throat, min(throat, 1.0)), (pitch, max(pitch, 1.0)))]
    # Pitch and throat move together, by speed alone: shifting them apart is what makes a voice sound like a machine's.
    slower = float(np.sqrt(throat / pitch))
    if kind in EGGS:  # a woman's strain in a deeper throat is taken for a man's (sneed, 2026-12-25)
        slower = min(slower, 1.0)
    x = stretch(x, slower * (1 + rng.uniform(-0.03, 0.03)))
    if rule["breath"]:
        x = airy(x, rule["breath"] * 0.7, rng)
    if rule["rough"]:
        x = rough(x, rule["rough"] * (0.6 if kind in ("Attack", "Block", "Hurt") else 1.0), rng)
    if rule.get("growl"):
        x = beat(x, rule["growl"]["hz"], rule["growl"]["depth"], rng)
    if animal is not None:
        a = stretch(read(raw, takes, animal), 1 / (rule["animal"]["pitch"] * (1.06 if sex == "F" else 0.96)))
        how, loud_ = rule["animal"], rule["animal"]["gain"] * QUIET_ANIMAL.get(kind, 1.0)
        if how.get("fused") and kind not in EGGS:  # fused, the animal's rasp and colour make a man of her
            brief = {"Attack": 0.5, "Block": 0.5, "Hurt": 0.5, "Plead": 0.0, "Strain": 0.0, "Relief": 0.3}.get(kind, 1.0)
            x = fuse(x, a, loud_, how.get("own", 0.2), how.get("lead", 0.0) * brief, how.get("tail", 0.0) * brief)
        else:
            x = blend(x, a, loud_)
    if "trill" in rule:
        t = rule["trill"]
        x = trill(x, t["hz"], t["cents"], t["depth"], t["start"], rng)
    if rule["dark"]:
        x = tilt(x, rule["dark"])
    _, seconds, loud = KINDS[kind]
    return finish(room(warm(x, rule.get("bright", -11.0)), rng), seconds, loud + rng.uniform(-1.5, 0.7))


# ---- The Guess: it has heard thousands of people over a telephone and seen none. It answers with their voices, a few at once and not
# quite together, some of them backwards, down the line they came by.

def telephone(x, rng, wet=1.0):
    y = band(x, 320, 3200)
    y = np.tanh(3.0 * y / (np.abs(y).max() + 1e-9)) / 1.2
    y = np.round(y * 40) / 40  # the exchange's coarse steps
    return band(y, 250, 3600) * wet + x / (np.abs(x).max() + 1e-9) * (1 - wet)


def stutter(x, rng, at, length, times):
    """The line sticks: a short piece of the cry comes again and again."""
    i, n = int(at * len(x)), int(length * RATE)
    piece = x[i:i + n] * np.hanning(len(x[i:i + n])) ** 0.3
    return np.concatenate([x[:i]] + [piece] * times + [x[i + n:]])


def place(out, x, at, gain):
    i = int(at * RATE)
    n = min(len(x), len(out) - i)
    if n > 0:
        out[i:i + n] += x[:n] * gain
    return out


def line_tone(n, start=0.0):
    t = np.arange(n) / RATE + start
    return 0.5 * np.sin(2 * np.pi * 350 * t) + 0.5 * np.sin(2 * np.pi * 440 * t)


def line_noise(n, rng):
    """Hiss, mains hum, and the odd crackle of a wet cable."""
    t = np.arange(n) / RATE
    crackle = np.zeros(n)
    for i in rng.integers(0, n, max(1, int(n / RATE * 14))):
        k = min(n - i, 90)
        crackle[i:i + k] += rng.uniform(0.2, 1) * rng.normal(size=k) * np.exp(-np.arange(k) / 18)
    return 0.05 * band(rng.normal(size=n), 400, 3000) + 0.05 * np.sin(2 * np.pi * 100 * t) + 0.02 * np.sin(2 * np.pi * 300 * t) + 0.35 * crackle


def make_guess(raw, takes, kind, number):
    rng = np.random.default_rng(seed("Guess", kind, number))
    _, _, seconds, loud = GUESS[kind]
    n = int(seconds * RATE)
    out = np.zeros(n + RATE)
    unit = lambda y: y / (np.sqrt(np.mean(y ** 2)) + 1e-9)
    if kind == "Idle":  # whispers, cut up and backwards so no word is left, over a deep breath like a bellows
        for k in range(16):
            w = read(raw, takes, takes["extra"]["whisper"][rng.integers(len(takes["extra"]["whisper"]))])
            c = int(rng.uniform(0.18, 0.5) * RATE)
            i = rng.integers(0, max(1, len(w) - c))
            piece = stretch(unit(w[i:i + c][::-1] if k % 3 else w[i:i + c]), rng.uniform(0.85, 1.35))
            place(out, piece * np.hanning(len(piece)), rng.uniform(0, seconds - 0.6), rng.uniform(0.2, 0.7))
        for k in range(5):  # and a few of them hum along, low, the wrong way round
            v = takes["human"][SEX["FM"[k % 2]]]["Downed"]
            piece = stretch(unit(read(raw, takes, v[rng.integers(len(v))]))[::-1][:RATE], rng.uniform(1.1, 1.6))
            place(out, piece * np.hanning(len(piece)), rng.uniform(0, seconds - 1.2), rng.uniform(0.7, 1.3))
        out = telephone(out, rng) * 0.8
        t = np.arange(len(out)) / RATE
        bellows = band(rng.normal(size=len(out)), 60, 420) * np.maximum(0, np.sin(2 * np.pi * t / (seconds / 2) + rng.uniform(0, 1))) ** 2
        out += 0.45 * unit(bellows) * 0.3 + 0.12 * line_tone(len(out)) * envelope(out, 6) / envelope(out, 6).max()
    else:
        of = "Attack" if kind == "Effort" else kind
        both = takes["human"]["female"][of] + takes["human"]["male"][of]
        for k, take in enumerate(choose(both, 4 if kind in ("Hurt", "Effort", "Block") else 5, rng)):
            v = unit(read(raw, takes, take)[:n])
            v = stretch(v, [1.0, 1.32, 0.86, 1.55, 1.12][k] * rng.uniform(0.96, 1.04))
            if k in (1, 4):
                v = v[::-1].copy()
            if k == 0 and kind in ("Pain", "Death", "Anger", "Fear", "Vicious") and len(v) > RATE * 0.5:
                v = stutter(v, rng, rng.uniform(0.25, 0.45), rng.uniform(0.045, 0.09), int(rng.integers(4, 8)))
            place(out, v, [0, 0.02, 0.055, 0.0, 0.11][k] * rng.uniform(0.6, 1.4), [1.0, 0.8, 0.55, 0.75, 0.4][k])
        deep = stretch(out, 1.9)[:len(out)]  # the chest it came out of
        out = 0.72 * unit(telephone(out, rng)) + 0.5 * unit(rough(out, 0.5, rng)) + 0.45 * unit(band(deep, 50, 500))
        out *= 0.2
        out += 0.25 * line_tone(len(out)) * envelope(out, 14) / envelope(out, 14).max()
        if kind == "Death":  # the voices drop out, the receiver goes down, and there is only the line
            cut = int(1.75 * RATE)
            out[cut:] = 0
            out[cut - 400:cut] *= np.linspace(1, 0, 400)
            click = rng.normal(size=700) * np.exp(-np.arange(700) / 70)
            place(out, click, cut / RATE + 0.08, 0.6)
            place(out, click[::-1], cut / RATE + 0.2, 0.25)
            m = n - cut - int(0.34 * RATE)
            place(out, telephone(line_tone(m), rng) * np.linspace(1, 0.35, m), cut / RATE + 0.34, 0.16)
    out = out[:n]
    if kind != "Idle" and kind != "Death":
        e = envelope(out, 20)
        out = out[:np.nonzero(e > e.max() * 0.03)[0][-1] + 1]
    out = out + line_noise(len(out), rng) * 0.12 * (0.4 + envelope(out, 8) / envelope(out, 8).max())
    if kind in ("Idle", "Death"):
        k = RATE // 2
        out[-k:] *= 10 ** (-40 * np.linspace(0, 1, k) ** 1.3 / 20)
    else:
        out = room(settle(out, -20), rng)
    return finish(warm(out), seconds, loud)


def write(path, x):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(OUT)
        x = resample_poly(np.pad(x, (0, -len(x) % 4)), OUT // 8000, RATE // 8000)
        w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())


def job(args):
    raw, takes, rule, cue, race, sex, kind, number, take, animal, spare = args
    if race == "Guess":
        x = make_guess(raw, takes, kind, number)
    else:
        # One that comes out faulty is made anew, then from another recording. `remake` says how many tries of a sound were
        # turned down by ear or by a sound classifier (it said robot, or a child).
        skip = takes["remake"].get("%s/%d" % (cue, number + 1), 0)
        tries = list(enumerate([take, take] + spare))
        for again, other in tries[min(skip, len(tries) - 1):]:
            x = make_cry(raw, takes, rule, race, sex, kind, other, number, animal, again)
            if not faults(x, 0.06):
                break
    write(SOUNDS / "cues" / cue / ("%d.wav" % (number + 1)), x)
    return ["%s/%d: %s" % (cue, number + 1, f) for f in faults(x)]


def plan(raw, takes, rules, only):
    jobs = []
    for race, rule in rules.items():
        if only and race not in only:
            continue
        for sex in rule["sexes"]:
            for kind, (count, *_) in KINDS.items():
                if kind in EGGS and not (rule["eggs"] and sex == "F"):
                    continue
                rng = np.random.default_rng(seed(race, sex, kind))
                count = count[sex] if isinstance(count, dict) else count
                pool = takes["human"][SEX[sex]][kind]
                if race == "Baseline":  # humans sound as sneed recorded them, wherever sneed did
                    own = takes["sneed"][SEX[sex]].get(kind)
                    pool, count = (own, len(own)) if own else (pool, count)
                cries = choose(pool, count, rng)
                animals = [None] * count
                layer = rule.get("animal")
                if layer and {kind, ANIMAL.get(kind, kind)} & set(layer.get("kinds", KINDS)):
                    animals = choose(takes["animals"][layer["group"]][ANIMAL.get(kind, kind)], count, rng)
                for i in range(count):
                    jobs.append((raw, takes, rule, "Voice_%s_%s_%s" % (race, sex, kind), race, sex, kind, i, cries[i], animals[i],
                                 [t for t in pool if t not in cries][:6]))
    if not only or "Guess" in only:
        for kind, (_, count, *_) in GUESS.items():
            jobs += [(raw, takes, None, "Guess_" + kind, "Guess", "", kind, i, None, None, []) for i in range(count)]
    return jobs


def write_cues(rules):
    rows = []
    for race, rule in rules.items():
        for sex in rule["sexes"]:
            for kind, cue in CUE.items():
                if kind in EGGS and not (rule["eggs"] and sex == "F"):
                    continue
                who = "%s %s" % (rule["label"], "woman" if sex == "F" else "man")
                rows.append({"defName": "Voice_%s_%s_%s" % (race, sex, kind), **cue, "label": who + " " + cue["label"], "loop": False,
                             "tone": {"wave": "saw", "hz": HZ[sex], "seconds": 0.25}})
    for kind, (cue, *_) in GUESS.items():
        rows.append({"defName": "Guess_" + kind, **cue, "loop": False, "tone": {"wave": "saw", "hz": 110, "seconds": 0.4}})
    CUES.write_text("[\n" + ",\n".join("  " + json.dumps(r, ensure_ascii=False) for r in rows) + "\n]\n", encoding="utf-8")


def write_credits(takes):
    page = SOUNDS / "CREDITS.txt"
    text = page.read_text(encoding="utf-8")
    before, _, after = text.partition(HEAD)
    _, _, after = after.partition("\n== ")
    lines = [HEAD, "cues/Voice_<race>_<F or M>_<kind>/*.wav, cues/Guess_*/*.wav | shifted, roughened and layered from the recordings below (Freesound, through the",
             "FSD50K data set, E. Fonseca et al., https://zenodo.org/records/4060432) and from the older Voice_* files of this game"]
    lines += ["%s | %s | %s | %s" % (r["what"], r["author"], r["licence"], r["page"]) for r in takes["recordings"].values()]
    page.write_text(before.rstrip() + "\n\n" + "\n".join(lines) + "\n" + ("\n== " + after if after else ""), encoding="utf-8")


def fetch(raw, takes):
    raw.mkdir(parents=True, exist_ok=True)
    for name, r in takes["recordings"].items():
        out = raw / (name + ".wav")
        if not out.exists():
            request = urllib.request.Request(r["url"], headers={"User-Agent": "game-asset-fetch/1.0 (python-urllib)"})
            out.write_bytes(urllib.request.urlopen(request, timeout=120).read())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--raw", required=True)
    ap.add_argument("--only", help="races by name, comma separated; Guess for the Guess")
    ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args()
    takes, rules = json.loads(LIST.read_text(encoding="utf-8")), load_rules()
    only = set(a.only.split(",")) if a.only else set()
    if only - set(rules) - {"Guess"}:
        raise SystemExit("no such voice: " + ", ".join(sorted(only - set(rules) - {"Guess"})))
    fetch(Path(a.raw), takes)
    jobs = plan(a.raw, takes, rules, only)
    for cue in {j[3] for j in jobs}:
        shutil.rmtree(SOUNDS / "cues" / cue, ignore_errors=True)
    with ProcessPoolExecutor(a.jobs) as pool:
        bad = [line for lines in pool.map(job, jobs, chunksize=8) for line in lines]
    write_cues(rules)
    write_credits(takes)
    print("%d files in %d cues" % (len(jobs), len({j[3] for j in jobs})))
    print("\n".join(["%d faults (faults())" % len(bad)] + bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
