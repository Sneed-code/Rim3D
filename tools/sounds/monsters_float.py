#!/usr/bin/env python3
"""Makes the sounds of the Onlooker and of looks that hurt (docs/design/voices.md "All eye and all mouth") into
game/Content/Rim3D/Sounds/cues/<Name>_<Kind>/<n>.wav, from the free recordings of assets/sound_monsters.json and the people of the races' voices.

  python tools/sounds/monsters_float.py --raw FOLDER [--only Onlooker,Gaze_Burn]

Laid together by monsters.py's Mix, in time with tools/monsters/acts_float.py. Needs ffmpeg, numpy and scipy. Same input, same files."""
import argparse
import json
import shutil
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import monsters as ms  # noqa: E402
import voices as v  # noqa: E402
from monsters import cue, wind_in  # noqa: E402
from voices import RATE, band, envelope  # noqa: E402

CUES = v.ROOT / "data" / "defs" / "SoundCues" / "MonstersFloat.json"
HEAD = "== The Onlooker and its looks (made by tools/sounds/monsters_float.py from assets/sound_monsters.json) =="
USED = ("bones", "snapbone", "flap", "flame", "out", "gas", "glass", "ting", "growl", "elk", "gasp", "breath", "cough", "bubbles", "wet", "surf", "splash", "thud", "swoosh", "fall")

# cue: what the game must know of it, how many takes, longest seconds, loudness (dB of its loudest third)
KINDS = {
    "Onlooker_Idle": (cue("the Onlooker breathes, and its eyes turn", 0.55, 50, 2.5), 5, 5.0, -20.0),
    "Onlooker_Call": (cue("the Onlooker wonders", 0.75, 90, 3), 3, 2.8, -15.5),
    "Onlooker_Hurt": (cue("the Onlooker is hit", 0.8, 90, 3), 5, 0.9, -13.5),
    "Onlooker_Effort": (cue("the Onlooker comes on", 0.7, 60, 2.5), 4, 0.7, -15.0),
    "Onlooker_Bite": (cue("all its teeth meet", 0.85, 60, 2.5), 4, 0.45, -12.5),
    "Onlooker_Roar": (cue("the Onlooker has seen you", 0.95, 260, 4, 0), 3, 2.6, -12.0),
    "Onlooker_Death": (cue("the Onlooker comes down", 0.95, 250, 4, 0), 3, 4.2, -13.0),
    "Gaze_Aim": (cue("an eye fills up", 0.7, 80, 3), 4, 0.85, -17.0),
    "Gaze_Burn": (cue("a look that burns", 0.9, 130, 3, 0), 4, 1.0, -13.0),
    "Gaze_Cold": (cue("a look that freezes", 0.9, 130, 3, 0), 4, 1.0, -13.5),
    "Gaze_Shove": (cue("a look that throws", 0.9, 130, 3, 0), 4, 0.9, -12.5),
    "Gaze_Rot": (cue("a look that rots", 0.9, 130, 3, 0), 4, 1.0, -13.5),
    "Gaze_Hit": (cue("the end of a look", 0.7, 70, 2.5), 5, 0.4, -15.0),
}


def eyes(m, at, db):
    """Small wet clicks: an eye going round in its socket, a lid coming off it."""
    for k in range(int(m.rng.integers(2, 5))):
        m.put(m.one("wet")[:RATE // 14], at + 0.07 * k + m.rng.uniform(0, 0.05), db - 2 * k, m.rng.uniform(0.45, 0.7), lo=500, longest=0.09)


def hum(m, at, db, seconds, low, high, rough=0.4, swell=0.3):
    """What holds it up, or fills an eye: no instrument's note, two that don't agree, unsteady."""
    n = int(seconds * RATE)
    way = np.linspace(0, 1, n)
    f = low * (high / low) ** (way ** 1.4)
    wobble = 1 + 0.012 * v.flutter(n, 7, m.rng)
    out = np.zeros(n)
    for k, (part, much) in enumerate(((1.0, 1.0), (1.507, 0.55), (2.02, 0.45), (2.96, 0.25), (4.07, 0.14))):
        out += much * np.sin(2 * np.pi * np.cumsum(f * part * wobble) / RATE + 1.7 * k) * (1 + rough * v.flutter(n, 11 + 5 * k, m.rng))
    air = band(m.rng.normal(size=n), max(80, low * 1.5), min(high * 6, 9000))
    m.put(out / np.std(out) + 0.55 * air / np.std(air), at, db, 0, swell=swell)


def onlooker(m, kind):
    r = m.rng
    if kind == "Idle":  # one long breath through all its gills at once, and the eyes
        hum(m, 0.0, -18, 5.0, 46, 50, swell=1.0)
        for k, group in enumerate(("breath", "breath")):
            m.put(v.rough(wind_in(m.one(group), 1.0), 0.7, r), 0.2 + 2.4 * k, -4, r.uniform(2.1, 2.7), hi=3000, longest=1.7)
            m.put(v.rough(m.one("breath"), 0.5, r), 1.5 + 2.4 * k, -6, r.uniform(2.2, 2.8), hi=2200, longest=1.4, swell=0.2)
        m.put(m.one("growl"), r.uniform(0.6, 2.2), -11, 2.6, hi=700, longest=2.2, swell=0.7)
        for _ in range(4):
            eyes(m, r.uniform(0.2, 4.4), -11)
        m.put(m.one("bubbles"), r.uniform(0.5, 3.0), -15, 1.7, hi=1800, longest=1.2, swell=0.3)
    elif kind == "Call":  # a question, asked with a throat that size
        m.put(v.rough(m.one("growl"), 0.8, r), 0.0, 0, 2.0, hi=1600, longest=1.6, swell=0.35)
        m.put(v.rough(m.throat("male", "Anger"), 1.0, r), 0.5, -7, 2.7, hi=1500, longest=1.5, swell=0.4)
        m.put(m.one("elk"), 0.7, -8, 2.4, hi=1800, longest=1.4, swell=0.5)
        for k in range(5):
            eyes(m, 0.25 + 0.30 * k, -7)
        m.put(wind_in(m.one("gasp"), 0.6), 1.9, -7, 2.0, hi=2600, longest=0.8)
    elif kind == "Hurt":
        m.put(m.one("wet"), 0.0, -1, 0.9, longest=0.35)
        m.put(v.rough(m.throat("male", "Hurt" if m.number % 2 else "Pain"), 0.9, r), 0.02, 0, r.uniform(1.8, 2.2), hi=2800, longest=0.75)
        m.put(v.rough(m.one("cough"), 0.6, r), 0.03, -4, 1.9, longest=0.6)
        eyes(m, 0.1, -8)
    elif kind == "Effort":
        m.put(v.rough(m.one("growl"), 0.7, r), 0.0, 0, 1.45, hi=2200, longest=0.55, swell=0.06)
        m.put(m.one("gasp"), 0.0, -4, 1.7, longest=0.4)
        m.put(m.one("swoosh"), 0.10, -4, 2.2)
    elif kind == "Bite":  # they don't meet all at once
        for k in range(7):
            m.put(m.one("snapbone"), 0.004 * k + r.uniform(0, 0.012), -1.5 * k, r.uniform(1.0, 1.7), longest=0.18)
        m.put(m.one("thud"), 0.0, -1, 0.85, longest=0.2)
        m.put(m.one("wet"), 0.02, -5, 0.9, longest=0.3)
    elif kind == "Roar":  # it fills itself, then lets all of it go
        m.put(wind_in(m.one("gasp"), 0.7), 0.0, -4, 1.9, hi=3500, longest=0.5)
        for k in range(3):
            c = v.rough(m.throat("male", "Anger"), 1.0, r)
            m.put(c, 0.38 + 0.03 * k, -1 - 2 * k, (2.3, 1.9, 2.9)[k], hi=3200, longest=1.9, swell=0.05)
        m.put(v.rough(m.one("growl"), 0.9, r), 0.36, 1, 1.7, longest=2.0, swell=0.08)
        m.put(v.rough(m.one("elk"), 1.0, r), 0.40, -4, 2.2, longest=1.9, swell=0.12)
        m.put(m.one("bubbles"), 0.45, -10, 1.0, longest=1.7)
        hum(m, 0.35, -9, 2.0, 62, 44, 0.9, 0.05)
        for k in range(9):
            eyes(m, 0.05 + 0.05 * k, -9)
    elif kind == "Death":  # what held it up lets go; it lands at 0.6 s, rolls, and the breath runs out of it
        hum(m, 0.0, -7, 0.75, 70, 24, 0.9, 0.02)
        c = v.rough(m.throat("male", "Pain"), 1.0, r)
        m.put(c, 0.0, 0, 2.3, hi=2600, longest=0.9)
        m.put(m.one("thud"), 0.58, 2, 1.6)
        m.put(m.one("fall"), 0.58, -2, 1.3, longest=1.0)
        m.put(m.one("wet"), 0.60, -1, 1.5, longest=0.7)
        for k in range(8):  # the stalks, after it
            m.put(m.one("thud" if k % 3 else "wet"), 0.72 + 0.075 * k + r.uniform(0, 0.04), -7 - 0.7 * k, r.uniform(0.7, 1.0), longest=0.25)
        m.put(m.one("thud"), 1.12, -5, 1.4, longest=0.4)
        m.put(v.rough(m.one("breath"), 0.8, r), 1.35, -5, 3.0, hi=2200, longest=2.4, swell=0.15)
        m.put(m.one("bubbles"), 1.6, -10, 1.7, hi=1800, longest=2.0, swell=0.3)
        eyes(m, 2.4, -14)


def gaze(m, kind):
    r = m.rng
    if kind == "Aim":  # it fills: up, and thinner, until it can't hold any more
        hum(m, 0.0, 0, 0.8, 150, 640, 0.5, 0.75)
        m.put(wind_in(m.one("breath"), 0.8), 0.0, -7, 1.1, longest=0.75)
        eyes(m, 0.02, -8)
        return
    if kind == "Hit":
        m.put(m.one("flame"), 0.0, 0, 0.6, longest=0.3)
        m.put(m.one("thud"), 0.0, -4, 0.8, longest=0.15)
        m.put(m.one("glass")[:RATE // 8], 0.01, -15, 0.8, longest=0.12)
        return
    hum(m, 0.0, -4, 0.62, {"Burn": 190, "Cold": 420, "Shove": 88, "Rot": 120}[kind], {"Burn": 130, "Cold": 360, "Shove": 40, "Rot": 95}[kind], 0.9, 0.01)
    if kind == "Burn":
        m.put(m.one("flame"), 0.0, 1, 0.75, longest=0.8)
        m.put(m.one("gas"), 0.0, -4, 0.8, lo=400, longest=0.7)
        m.put(m.one("out"), 0.55, -7, 1.0, longest=0.4)
    elif kind == "Cold":  # ice taking hold, all along the line
        for k in range(8):
            m.put(m.one("glass"), 0.012 * k * k + r.uniform(0, 0.02), -5 - k, r.uniform(0.7, 1.3), lo=1200, longest=0.3)
        m.put(m.one("ting"), 0.0, -9, 0.6, lo=1500, longest=0.6)
        m.put(m.one("breath"), 0.0, -4, 0.8, lo=900, longest=0.8)
    elif kind == "Shove":
        m.put(m.one("thud"), 0.0, 2, 1.7, longest=0.5)
        m.put(m.one("swoosh"), 0.0, 0, 1.6)
        m.put(m.one("surf"), 0.0, -5, 0.8, hi=2500, longest=0.8)
    else:
        m.put(m.one("bubbles"), 0.0, 0, 0.75, longest=0.9)
        m.put(m.one("wet"), 0.03, -1, 0.8, longest=0.5)
        m.put(m.one("gas"), 0.1, -7, 0.6, lo=1500, longest=0.8)


MAKE = {"Onlooker": onlooker, "Gaze": gaze}


def takes():
    old, people = json.loads(ms.LIST.read_text(encoding="utf-8")), json.loads(v.LIST.read_text(encoding="utf-8"))
    ours = {t["from"] for g in USED for t in old["takes"][g]}
    cries = {t["from"] for kind in ("Anger", "Hurt", "Pain") for t in people["human"]["male"][kind]}
    return {"recordings": {**{k: q for k, q in old["recordings"].items() if k in ours}, **{k: q for k, q in people["recordings"].items() if k in cries}}}


def make(raw, name, number):
    _, _, seconds, loud = KINDS[name]
    who, kind = name.split("_")
    m = ms.Mix(raw, name, number)
    MAKE[who](m, kind)
    e = envelope(m.out, 20)
    x = m.out[:min(np.nonzero(e > e.max() * 0.004)[0][-1] + 1, int(seconds * RATE))]
    x = v.settle(x, v.db(envelope(x, 25)[-1] / envelope(x, 25).max()))
    x = v.room(x, m.rng, wet=0.12)
    x = v.warm(x, -5.0 if who == "Onlooker" else 0.0)
    return v.finish(x, seconds + 0.2, loud + m.rng.uniform(-1, 0.5))


def job(args):
    raw, name, number = args
    x = make(raw, name, number)
    v.write(v.SOUNDS / "cues" / name / f"{number + 1}.wav", x)
    return ["%s/%d: %s" % (name, number + 1, f) for f in v.faults(x) if f.startswith("ends")]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--raw", required=True)
    ap.add_argument("--only", help="names or cues, comma separated")
    ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args()
    only = a.only.split(",") if a.only else []
    names = [n for n in KINDS if not only or n in only or n.split("_")[0] in only]
    if not names:
        raise SystemExit("no such cue: " + a.only)
    v.fetch(Path(a.raw), takes())
    for n in names:
        shutil.rmtree(v.SOUNDS / "cues" / n, ignore_errors=True)
    jobs = [(a.raw, n, i) for n in names for i in range(KINDS[n][1])]
    with ProcessPoolExecutor(a.jobs) as pool:
        bad = [line for lines in pool.map(job, jobs) for line in lines]
    rows = [{"defName": n, **c, "loop": False, "tone": {"wave": "saw", "hz": 90, "seconds": 0.3}} for n, (c, *_) in KINDS.items()]
    CUES.write_text("[\n" + ",\n".join("  " + json.dumps(q, ensure_ascii=False) for q in rows) + "\n]\n", encoding="utf-8")
    page = v.SOUNDS / "CREDITS.txt"
    before, _, after = page.read_text(encoding="utf-8").partition(HEAD)
    _, _, after = after.partition("\n== ")
    lines = [HEAD, "cues/Onlooker_*/*.wav, cues/Gaze_*/*.wav | cut, slowed and layered from the recordings listed with the three other monsters above and from the",
             "people listed with the races' voices"]
    page.write_text(before.rstrip() + "\n\n" + "\n".join(lines) + "\n" + ("\n== " + after if after else ""), encoding="utf-8")
    print("\n".join(["%d files in %d cues, %d faults" % (len(jobs), len(names), len(bad))] + bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
