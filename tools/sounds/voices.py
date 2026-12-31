#!/usr/bin/env python3
"""Makes every race's voice (docs/design/voices.md) into game/Content/Rim3D/Sounds/cues/Voice_<Race>_<F|M>_<Kind>/<n>.wav, and the
Guess's into Guess_<Kind>/, from free recordings of real people and animals.

  python tools/sounds/voices.py --raw FOLDER            fetch what FOLDER lacks, make everything, rewrite cues and credits
  python tools/sounds/voices.py --raw FOLDER --only WolfKin,Guess

The rules are data: data/defs/Voices/Voices.json (`make`) says how each race differs from a human, assets/sound_voices.json which
recordings there are. A lineage without a Voices def is not made here: the game gives it the human voice at its own size.
The sounds are in Git; run this only to change them. Needs ffmpeg, numpy, scipy and praat-parselmouth. Same input, same files.
"""
import argparse, hashlib, json, shutil, subprocess, sys, urllib.request, wave
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
import parselmouth
from parselmouth.praat import call
from scipy.signal import butter, lfilter, resample, sosfiltfilt

ROOT = Path(__file__).resolve().parents[2]
LIST = ROOT / "assets" / "sound_voices.json"
RULES = ROOT / "data" / "defs" / "Voices" / "Voices.json"
LINEAGES = ROOT / "data" / "defs" / "Lineages" / "Lineages.json"
CUES = ROOT / "data" / "defs" / "SoundCues" / "Voices.json"
SOUNDS = ROOT / "game" / "Content" / "Rim3D" / "Sounds"
RATE = 32000
HEAD = "== The races' voices (made by tools/sounds/voices.py from assets/sound_voices.json) =="
SEX = {"F": "female", "M": "male"}
# kind: how many takes, longest seconds, loudness (dB of its loudest third), fade out seconds
KINDS = {"Hurt": (5, 0.75, -13.0, 0.06), "Pain": (4, 1.4, -12.5, 0.15), "Death": (4, 2.4, -13.0, 0.5), "Downed": (3, 2.2, -16.0, 0.3),
         "Effort": (4, 0.6, -14.0, 0.06), "Anger": (3, 1.6, -12.5, 0.2), "Fear": (3, 1.3, -14.0, 0.15)}
# what the game needs to know of each kind of cry
CUE = {"Hurt": {"label": "grunts at a hit", "volume": 0.75, "range": 80, "near": 2, "priority": 1, "chance": 0.5, "minDamage": 3, "cooldown": 5},
       "Pain": {"label": "cries out at a bad hit", "volume": 0.85, "range": 140, "near": 2.5, "priority": 1, "chance": 0.8, "minDamage": 3, "cooldown": 3},
       "Death": {"label": "dies", "volume": 0.9, "range": 250, "near": 3, "priority": 0},
       "Downed": {"label": "lies hurt and moans", "volume": 0.6, "range": 60, "near": 2, "priority": 1, "every": [6, 14]},
       "Effort": {"label": "strains at a blow", "volume": 0.55, "range": 40, "near": 1.5, "priority": 2, "chance": 0.3, "cooldown": 2.5},
       "Anger": {"label": "shouts in anger", "volume": 0.85, "range": 160, "near": 3, "priority": 1, "chance": 0.5, "cooldown": 12},
       "Fear": {"label": "gasps in fear", "volume": 0.7, "range": 70, "near": 2, "priority": 1, "chance": 0.6, "cooldown": 8}}
HZ = {"F": 480, "M": 240}
GUESS = {"Idle": ({"label": "the Guess, to itself", "volume": 0.55, "range": 45, "near": 2.5, "priority": 1}, 5, 5.0, -19.0),
         "Hurt": ({"label": "the Guess is hit", "volume": 0.8, "range": 90, "near": 3, "priority": 1}, 5, 0.9, -13.0),
         "Pain": ({"label": "the Guess is badly hit", "volume": 0.9, "range": 160, "near": 3, "priority": 1}, 4, 1.7, -12.5),
         "Death": ({"label": "the Guess hangs up", "volume": 0.95, "range": 250, "near": 4, "priority": 0}, 3, 4.2, -13.5),
         "Effort": ({"label": "the Guess swings", "volume": 0.7, "range": 60, "near": 2.5, "priority": 1}, 4, 0.8, -13.5),
         "Anger": ({"label": "the Guess has heard you", "volume": 0.95, "range": 250, "near": 4, "priority": 0}, 3, 2.6, -12.5),
         "Fear": ({"label": "the Guess copies someone afraid", "volume": 0.75, "range": 90, "near": 3, "priority": 1}, 3, 1.8, -14.0)}


def seed(*what):
    return int.from_bytes(hashlib.sha256("|".join(map(str, what)).encode()).digest()[:8], "little")


def load_rules():
    raw = {d["defName"]: d for d in json.loads(RULES.read_text(encoding="utf-8"))}
    lineages = {d["defName"]: d for d in json.loads(LINEAGES.read_text(encoding="utf-8")) if not d.get("abstract")}
    base = raw["VoiceBase"]["make"]
    rules = {}
    for name, d in raw.items():
        if d.get("abstract"):
            continue
        rules[name] = {**base, **d.get("make", {}), "label": d["label"], "sexes": "F" if lineages[name].get("womenOnly") else "FM"}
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
    """One take: mono, 32 kHz, its rumble gone, starting on the sound."""
    src = take["from"]
    path = SOUNDS / "cues" / src[4:] if src.startswith("own:") else Path(raw) / (src + ".wav")
    args = ["ffmpeg", "-hide_banner", "-loglevel", "error"]
    if "start" in take:
        args += ["-ss", str(take["start"]), "-t", str(take["seconds"])]
    args += ["-i", str(path), "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"]
    x = np.frombuffer(subprocess.run(args, check=True, capture_output=True).stdout, np.float32).astype(np.float64)
    x = band(x, 70, None)
    x /= np.abs(x).max() + 1e-9
    e = envelope(x, 40)
    on = np.nonzero(e > e.max() * 0.06)[0]
    return x[max(0, on[0] - RATE // 100):min(len(x), on[-1] + RATE // 20)]


def pitch_of(x):
    """The voice's pitch along the take: (times, hz, 0 where it has none)."""
    if len(x) < RATE * 0.08:
        return np.array([0.0]), np.array([0.0])
    p = parselmouth.Sound(x, RATE).to_pitch_ac(pitch_floor=75, pitch_ceiling=1500)
    return p.xs(), p.selected_array["frequency"]


def repitch(x, ratio):
    """Another pitch with the same throat and length (PSOLA). Small steps only: the rest is done by `stretch`."""
    ratio = float(np.clip(ratio, 0.7, 1.4))
    if abs(ratio - 1) < 0.02 or len(x) < RATE * 0.12:
        return x
    f = pitch_of(x)[1]
    if np.mean(f > 0) < 0.25:
        return x
    s = parselmouth.Sound(x, RATE)
    m = call(s, "To Manipulation", 0.01, 75, 1500)
    tier = call(m, "Extract pitch tier")
    call(tier, "Multiply frequencies", 0, s.duration, ratio)
    call([m, tier], "Replace pitch tier")
    y = call(m, "Get resynthesis (overlap-add)").values[0]
    return y[:len(x)] if len(y) >= len(x) else np.pad(y, (0, len(x) - len(y)))


def rough(x, amount, rng):
    """Tears the voice as a strained throat does: every second beat of the cords is weaker, unevenly, then it is driven."""
    t, f = pitch_of(x)
    f = np.where(f > 0, f, np.median(f[f > 0]) if np.any(f > 0) else 180.0)
    hz = np.interp(np.arange(len(x)) / RATE, t, f) / 2
    while np.median(hz) > 190:
        hz = hz / 2  # a scream's half pitch is still a tone: go down to where it is heard as tearing
    wander = np.interp(np.arange(len(x)), np.linspace(0, len(x), 3 + len(x) // 500), rng.normal(0, 0.16, 3 + len(x) // 500))
    phase = 2 * np.pi * np.cumsum(hz * (1 + wander)) / RATE
    y = x * (1 - amount * 0.75 * (0.5 + 0.5 * np.sin(phase)))
    drive = 1 + 5 * amount
    return np.tanh(drive * y / (np.abs(y).max() + 1e-9)) / np.tanh(drive)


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
    n = len(x)
    wander = np.interp(np.arange(n), np.linspace(0, n, 4 + n // 2000), rng.normal(0, 0.12, 4 + n // 2000))
    return x * (1 - depth * (0.5 + 0.5 * np.sin(2 * np.pi * np.cumsum(hz * (1 + wander)) / RATE)))


def blend(voice, animal, gain):
    """The animal under the voice: it starts with it, swells with it, and runs on a little."""
    n = max(len(voice), min(len(animal), int(len(voice) * 1.25)))
    v, a = np.pad(voice, (0, n - len(voice))), np.pad(animal[:n], (0, max(0, n - len(animal))))
    shaped = a * (envelope(v) / envelope(a)) ** 0.5
    rms = lambda y: np.sqrt(np.mean(y ** 2) + 1e-12)
    return v / rms(v) + gain * (0.6 * shaped / rms(shaped) + 0.4 * a / rms(a))


def finish(x, seconds, loud, fade):
    x = band(x, 60, None)
    x = x[:int(seconds * RATE)].copy()
    n = RATE // 250
    x[:n] *= np.linspace(0, 1, n)
    n = min(int(len(x) * 0.6), int(fade * RATE))
    x[-n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 1.5
    h = RATE // 20
    if len(x) < 2 * h:
        x = np.pad(x, (0, 2 * h - len(x)))
    for _ in range(3):  # to its loudness; what sticks out is rounded off under -1 dB
        b = np.sqrt(np.mean(x[:len(x) // h * h].reshape(-1, h) ** 2, axis=1))
        x *= 10 ** ((loud - db(np.sort(b)[-max(1, len(b) // 3):].mean())) / 20)
        over = np.abs(x) > 0.6
        x[over] = np.sign(x[over]) * (0.6 + 0.28 * np.tanh((np.abs(x[over]) - 0.6) / 0.28))
    return x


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


def make_cry(raw, takes, rule, race, sex, kind, take, number, animal):
    rng = np.random.default_rng(seed(race, sex, kind, number))
    x = read(raw, takes, take)
    throat, pitch = rule["throat"], rule["pitch"]
    if sex == "F":  # the women of a deep-voiced race go down less far, so they still sound like women
        throat, pitch = [v if v == lift else 1 + (v - 1) * rule["womenShare"] for v, lift in ((throat, min(throat, 1.0)), (pitch, max(pitch, 1.0)))]
    if take.get("sex") == "male" and sex == "F":  # a man's cry in a woman's throat
        throat, pitch = throat * 0.85, pitch * 1.6
    pitch *= 1 + rng.uniform(-0.03, 0.03)
    x = stretch(x[:int(KINDS[kind][1] * 1.3 * RATE)], throat)  # lowers pitch and throat together
    x = repitch(x, pitch * throat)
    if rule["breath"]:
        x = airy(x, rule["breath"], rng)
    if rule["rough"]:
        x = rough(x, rule["rough"], rng)
    if "growl" in rule:
        x = beat(x, rule["growl"]["hz"], rule["growl"]["depth"], rng)
    if animal is not None:
        a = stretch(read(raw, takes, animal), 1 / (rule["animal"]["pitch"] * (1.06 if sex == "F" else 0.96)))
        x = blend(x, a, rule["animal"]["gain"])
    if rule["dark"]:
        x = tilt(x, rule["dark"])
    _, seconds, loud, fade = KINDS[kind]
    return finish(x, seconds, loud, fade)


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
        both = takes["human"]["female"][kind] + takes["human"]["male"][kind]
        for k, take in enumerate(choose(both, 4 if kind in ("Hurt", "Effort") else 5, rng)):
            v = unit(read(raw, takes, take)[:n])
            v = stretch(v, [1.0, 1.32, 0.86, 1.55, 1.12][k] * rng.uniform(0.96, 1.04))
            if k in (1, 4):
                v = v[::-1].copy()
            if k == 0 and kind in ("Pain", "Death", "Anger", "Fear") and len(v) > RATE * 0.5:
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
    return finish(out, seconds, loud, 0.5 if kind in ("Idle", "Death") else 0.12)


def write(path, x):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())


def job(args):
    raw, takes, rule, cue, race, sex, kind, number, take, animal = args
    x = make_guess(raw, takes, kind, number) if race == "Guess" else make_cry(raw, takes, rule, race, sex, kind, take, number, animal)
    write(SOUNDS / "cues" / cue / ("%d.wav" % (number + 1)), x)


def has_cue(race, sex, kind):
    """Baseline humans keep sneed's own recordings, and the older grunts and moans, where there are some."""
    if race != "Baseline":
        return True
    return kind not in ("Hurt", "Downed") and not (kind == "Death" and sex == "F")


def plan(raw, takes, rules, only):
    jobs = []
    for race, rule in rules.items():
        if only and race not in only:
            continue
        for sex in rule["sexes"]:
            for kind, (count, *_) in KINDS.items():
                if not has_cue(race, sex, kind):
                    continue
                rng = np.random.default_rng(seed(race, sex, kind))
                cries = choose(takes["human"][SEX[sex]][kind], count, rng)
                animals = [None] * count
                layer = rule.get("animal")
                if layer and kind in layer.get("kinds", KINDS):
                    animals = choose(takes["animals"][layer["group"]][kind], count, rng)
                for i in range(count):
                    jobs.append((raw, takes, rule, "Voice_%s_%s_%s" % (race, sex, kind), race, sex, kind, i, cries[i], animals[i]))
    if not only or "Guess" in only:
        for kind, (_, count, *_) in GUESS.items():
            jobs += [(raw, takes, None, "Guess_" + kind, "Guess", "", kind, i, None, None) for i in range(count)]
    return jobs


def write_cues(rules):
    rows = []
    for race, rule in rules.items():
        for sex in rule["sexes"]:
            for kind, cue in CUE.items():
                if has_cue(race, sex, kind):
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
             "FSD50K data set, E. Fonseca et al., https://zenodo.org/records/4060432) and from this game's own Voice_FemHit and Voice_FemDowned"]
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
        list(pool.map(job, jobs, chunksize=8))
    write_cues(rules)
    write_credits(takes)
    print("%d files in %d cues" % (len(jobs), len({j[3] for j in jobs})))
    return 0


if __name__ == "__main__":
    sys.exit(main())
