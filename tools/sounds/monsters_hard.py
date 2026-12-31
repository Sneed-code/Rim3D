#!/usr/bin/env python3
"""Makes the sounds of the Clatter and the Widow Fig, and of blows on china and wood (docs/design/voices.md "Things
that have no throat") into game/Content/Rim3D/Sounds/cues/<Name>_<Kind>/<n>.wav, from free recordings of real things. None of the three
has a voice: everything they say is said with what they are made of.

  python tools/sounds/monsters_hard.py --raw FOLDER [--only Clatter,WidowFig_Roar]

assets/sound_monsters_hard.json lists the recordings and pieces used, beside those of assets/sound_monsters.json. Laid together by
monsters.py's Mix, in time with tools/monsters/acts_hard.py. Needs ffmpeg, numpy and scipy. Same input, same files."""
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
from monsters import cue  # noqa: E402
from voices import RATE, envelope  # noqa: E402

LIST = v.ROOT / "assets" / "sound_monsters_hard.json"
CUES = v.ROOT / "data" / "defs" / "SoundCues" / "MonstersHard.json"
HEAD = "== The Clatter and the Widow Fig (made by tools/sounds/monsters_hard.py from assets/sound_monsters_hard.json) =="

SHARED = ("knock", "creak", "groan", "crack", "thud", "swoosh", "fall")  # groups of assets/sound_monsters.json used here too

# cue: what the game must know of it, how many takes, longest seconds, loudness (dB of its loudest third)
KINDS = {
    "Clatter_Idle": (cue("the Clatter puts itself straight", 0.5, 40, 2), 5, 3.6, -21.0),
    "Clatter_Hurt": (cue("the Clatter is chipped", 0.8, 70, 2.5), 6, 0.6, -13.5),
    "Clatter_Effort": (cue("the Clatter goes for somebody", 0.7, 55, 2), 5, 0.6, -15.0),
    "Clatter_Rattle": (cue("the Clatter shakes every piece it has", 0.95, 150, 3, 0), 3, 1.7, -12.5),
    "Clatter_Snap": (cue("its teeth meet", 0.7, 45, 2), 5, 0.25, -14.0),
    "Clatter_Rake": (cue("plates drawn across something", 0.7, 45, 2), 4, 0.5, -15.0),
    "Clatter_Whip": (cue("the knife on its tail comes round", 0.7, 45, 2), 4, 0.5, -15.0),
    "Clatter_Leap": (cue("the Clatter lets go of a wall", 0.7, 60, 2), 4, 0.6, -16.0),
    "Clatter_Death": (cue("a dinner service, dropped", 0.95, 160, 3, 0), 4, 2.6, -12.0),
    "Clatter_Step": (cue("a saucer put down in a hurry", 0.45, 60, 1.5, 2), 10, 0.16, -19.5),
    "WidowFig_Idle": (cue("the Widow Fig leans", 0.5, 45, 3), 4, 5.0, -21.0),
    "WidowFig_Hurt": (cue("the Widow Fig is cut", 0.8, 80, 3), 5, 0.9, -13.5),
    "WidowFig_Effort": (cue("the Widow Fig takes the strain", 0.7, 60, 3), 4, 0.8, -15.0),
    "WidowFig_Swing": (cue("a root comes round", 0.8, 70, 3), 4, 0.8, -14.0),
    "WidowFig_Slam": (cue("both roots come down", 0.95, 140, 4, 0), 3, 1.5, -11.5),
    "WidowFig_Crack": (cue("the first root lets go", 0.9, 150, 4, 0), 3, 1.3, -13.0),
    "WidowFig_Roar": (cue("the Widow Fig pulls itself up", 0.95, 250, 4, 0), 3, 2.7, -12.5),
    "WidowFig_Death": (cue("the Widow Fig comes down", 0.95, 250, 4, 0), 3, 4.6, -13.0),
    "WidowFig_Step": (cue("a root takes hold", 0.5, 60, 2.5, 2), 7, 0.5, -18.0),
    "Hit_China": (cue("a blow on china", 0.8, 70, 2.5), 6, 0.5, -13.5),
    "Hit_Wood": (cue("a blow on green wood", 0.8, 70, 2.5), 6, 0.5, -13.5),
}


def clatter(m, kind):
    r = m.rng
    if kind == "Idle":  # a cup turned the right way round, a plate slid home
        at = 0.05
        for k in range(r.integers(7, 11)):
            m.put(m.one("clink"), at, r.uniform(-14, -3), r.uniform(0.85, 1.3), longest=0.22)
            at += r.choice((0.06, 0.09, 0.33, 0.6))
        m.put(m.one("plates"), r.uniform(0.4, 1.8), -8, 1.1, longest=0.9, swell=0.05)
    elif kind == "Hurt":
        m.put(m.one("smash"), 0.0, 0, r.uniform(0.85, 1.05), longest=0.45)
        m.put(m.one("clink"), 0.0, -3, 0.9, longest=0.2)
        m.put(m.one("clink"), 0.07, -9, 1.2, longest=0.2)
    elif kind == "Effort":  # everything on it moves up one place
        m.put(m.one("plates"), 0.0, 0, r.uniform(0.7, 0.85), longest=0.45)
        for k in range(5):
            m.put(m.one("clink"), 0.03 * k + r.uniform(0, 0.02), -4 - k, r.uniform(0.8, 1.1), longest=0.12)
        m.put(m.one("swoosh"), 0.04, -9, 1.0, lo=500)
    elif kind == "Rattle":  # the crest first, then the ribs, then all of it, and it stops at once
        for k in range(34):
            x = k / 34
            m.put(m.one("clink"), 0.02 + 1.05 * x + r.uniform(-0.01, 0.01), -9 + 9 * np.sin(np.pi * min(1, x * 1.15)) - r.uniform(0, 4), r.uniform(0.75, 1.35), longest=0.16)
        for k in range(3):
            m.put(m.one("plates"), 0.12 + 0.28 * k, -2, 0.85, longest=0.5, swell=0.04)
        m.put(m.one("edge"), 0.2, -11, 1.3, longest=0.9, swell=0.2)
        m.put(m.one("clink"), 1.22, -5, 1.15, longest=0.3)
    elif kind == "Snap":
        for k in range(4):
            m.put(m.one("clink"), 0.008 * k, -2.5 * k, r.uniform(0.8, 1.1), longest=0.1)
        m.put(m.one("chip"), 0.0, -2, 1.1, longest=0.08)
    elif kind == "Rake":
        m.put(m.one("edge"), 0.0, -2, r.uniform(0.8, 1.0), longest=0.4)
        for k in range(4):
            m.put(m.one("clink"), 0.035 * k, -4 - k, 1.0, longest=0.12)
    elif kind == "Whip":
        m.put(m.one("whip"), 0.0, 0, 0.85, lo=300, longest=0.3)
        for k in range(9):  # link after link of it
            m.put(m.one("clink"), 0.01 + 0.013 * k, -11 + 0.6 * k, 1.25 - 0.05 * k, longest=0.07)
        m.put(m.one("edge"), 0.10, -9, 0.75, longest=0.25)
    elif kind == "Leap":
        for k in range(4):
            m.put(m.one("clink"), 0.012 * k, -3 - 2 * k, 1.0, longest=0.12)
        m.put(m.one("swoosh"), 0.04, -3, 1.1, lo=300)
        m.put(m.one("plates"), 0.03, -8, 0.9, longest=0.4)
    elif kind == "Death":  # legs at once, the heap at 0.3 s, and one saucer that takes its time
        m.put(m.one("plates"), 0.0, -7, 0.9, longest=0.4)
        for k, at in enumerate((0.05, 0.17, 0.29, 0.33)):
            m.put(m.one("smash"), at, (-6, -4, 0, -2)[k], r.uniform(0.9, 1.15), longest=1.3)
        m.put(m.one("thud"), 0.30, -7, 0.9, longest=0.2)
        for k in range(12):
            m.put(m.one("clink"), 0.45 + 0.9 * r.uniform() ** 1.5, -10 - 6 * r.uniform(), r.uniform(0.8, 1.3), longest=0.2)
        for k in range(9):  # round and round, faster and lower
            m.put(m.one("clink"), 1.25 + 0.95 * (1 - 0.80 ** k), -9 - 1.3 * k, 1.0, longest=0.12)
    elif kind == "Step":
        m.put(m.one("clink"), 0.0, 0, r.uniform(0.9, 1.25), longest=0.09)
        m.put(m.one("chip"), 0.004, -6, 1.2, longest=0.06)


def widow_fig(m, kind):
    r = m.rng
    if kind == "Idle":
        for k in range(2):
            m.put(m.one("creak"), 0.3 + 2.0 * k + r.uniform(0, 0.8), -3 * k, r.uniform(1.8, 2.5), hi=3000, longest=2.0, swell=0.3)
        m.put(m.one("leaves"), 0.1, -11, 1.1, longest=2.4, swell=0.6)
        m.put(m.one("leaves"), 2.3, -13, 1.2, longest=2.4, swell=0.6)
        m.put(m.one("knock"), r.uniform(1.0, 3.6), -14, 1.4, longest=0.2)  # the chair, against a root
    elif kind == "Hurt":
        m.put(m.one("crack"), 0.0, 0, r.uniform(0.9, 1.3), longest=0.4)
        m.put(m.one("creak"), 0.03, -4, r.uniform(0.8, 1.0), longest=0.6)
        m.put(m.one("leaves"), 0.02, -10, 0.9, longest=0.7)
    elif kind == "Effort":
        m.put(m.one("groan"), 0.0, -2, 1.3, longest=0.6)
        m.put(m.one("creak"), 0.0, 0, 1.0, longest=0.6, swell=0.05)
        m.put(m.one("leaves"), 0.05, -11, 0.8, longest=0.6)
    elif kind == "Swing":  # a mooring rope, and a tree behind it
        m.put(m.one("whip"), 0.02, 0, 1.8, longest=0.5)
        m.put(m.one("swoosh"), 0.0, -1, 2.2)
        m.put(m.one("leaves"), 0.05, -12, 0.8, longest=0.7)
        m.put(m.one("crack"), 0.13, -10, 1.0, longest=0.2)
    elif kind == "Slam":
        for k in range(2):
            m.put(m.one("thud"), 0.02 * k, -2 * k, 1.6, longest=0.6)
        m.put(m.one("fall"), 0.0, -3, 1.4, longest=1.0)
        m.put(m.one("crack"), 0.0, -5, 1.5, longest=0.4)
        m.put(m.one("leaves"), 0.05, -10, 0.9, longest=1.2)
    elif kind == "Crack":
        for k, at in enumerate((0.0, 0.16, 0.24, 0.50)):
            m.put(m.one("crack"), at, -2 * (k % 3), r.uniform(1.2, 1.8), longest=0.5)
        m.put(m.one("groan"), 0.1, -4, 1.5, longest=1.1)
    elif kind == "Roar":  # roots out of wet ground, one after another, and then everything above them
        for k in range(7):
            m.put(m.one("crack"), 0.02 + 0.09 * k + r.uniform(0, 0.04), -5 - r.uniform(0, 4), r.uniform(1.3, 1.9), longest=0.35)
        m.put(m.one("groan"), 0.05, 1, 2.0, longest=2.0, swell=0.2)
        m.put(m.one("creak"), 0.15, 0, 1.8, longest=2.1, swell=0.3)
        m.put(m.one("creak"), 0.3, -3, 1.1, longest=1.9, swell=0.3)
        m.put(m.one("rubble"), 0.05, -9, 1.6, hi=900, longest=1.2)
        for k in range(4):  # the shake
            m.put(m.one("leaves"), 0.55 + 0.28 * k, -7 - k, 0.75, longest=0.8, swell=0.05)
    elif kind == "Death":  # 0.35 s it gives, 1.15 it is down
        for k in range(8):
            m.put(m.one("crack"), 0.1 + 0.13 * k + r.uniform(0, 0.05), -4 - r.uniform(0, 4), r.uniform(1.2, 1.7), longest=0.4)
        m.put(m.one("groan"), 0.0, -1, 2.2, longest=1.4)
        m.put(m.one("creak"), 0.2, -2, 1.7, longest=1.2)
        for at in (1.10, 1.17):
            m.put(m.one("fall"), at, 0, 1.6, longest=1.6)
            m.put(m.one("thud"), at, 0, 1.8)
        for k in range(4):
            m.put(m.one("leaves"), 1.1 + 0.4 * k, -8 - 3 * k, 1.0, longest=1.5, swell=0.05)
        m.put(m.one("knock"), 1.9, -9, 1.2, longest=0.2)  # the chair
        m.put(m.one("knock"), 2.13, -14, 1.3, longest=0.2)
        m.put(m.one("creak"), 2.7, -13, 2.6, longest=1.6, swell=0.3)
    elif kind == "Step":
        m.put(m.one("thud"), 0.0, 0, 1.2, longest=0.35)
        m.put(m.one("creak"), 0.0, -9, 0.9, longest=0.4)
        m.put(m.one("leaves"), 0.0, -16, 0.8, longest=0.3)


def hit(m, kind):
    r = m.rng
    if kind == "China":
        m.put(m.one("smash"), 0.0, 0, r.uniform(0.85, 1.1), longest=0.4)
        m.put(m.one("clink"), 0.0, -4, 1.0, longest=0.15)
        m.put(m.one("thud"), 0.0, -9, 0.8, longest=0.12)
    elif kind == "Wood":
        m.put(m.one("knock"), 0.0, -2, 1.2, longest=0.2)
        m.put(m.one("crack"), 0.0, 0, 1.1, longest=0.35)
        m.put(m.one("thud"), 0.0, -6, 0.9, longest=0.2)


MAKE = {"Clatter": clatter, "WidowFig": widow_fig, "Hit": hit}


def takes():
    """Both lists as one: the older monsters' wood, thuds and air serve here too."""
    old, new = (json.loads(p.read_text(encoding="utf-8")) for p in (ms.LIST, LIST))
    groups = {**old["takes"], **new["takes"]}
    ours = {t["from"] for g, q in groups.items() if g in new["takes"] or g in SHARED for t in q}
    return {"recordings": {k: q for k, q in {**old["recordings"], **new["recordings"]}.items() if k in ours}, "takes": groups}


class Mix(ms.Mix):
    def __init__(self, raw, name, number):
        super().__init__(raw, name, number)
        self.takes = takes()


def make(raw, name, number):
    _, _, seconds, loud = KINDS[name]
    who, kind = name.split("_")
    m = Mix(raw, name, number)
    MAKE[who](m, kind)
    e = envelope(m.out, 20)
    x = m.out[:min(np.nonzero(e > e.max() * 0.004)[0][-1] + 1, int(seconds * RATE))]
    x = v.settle(x, v.db(envelope(x, 25)[-1] / envelope(x, 25).max()))
    if kind != "Step" and who != "Hit":
        x = v.room(x, m.rng, wet=0.10)
    x = v.warm(x, 4.0 if "Clatter" in name or "China" in name else -2.0)
    tail = len(x) // 3  # a cup rings on for longer than anybody listens
    x[-tail:] *= np.linspace(1, 0, tail) ** 1.5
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
    lines = [HEAD, "cues/Clatter_*/*.wav, cues/WidowFig_*/*.wav, cues/Hit_China|Hit_Wood/*.wav | cut, slowed and layered from the recordings",
             "below (Freesound, through the FSD50K data set, E. Fonseca et al., https://zenodo.org/records/4060432) and from those of the three other monsters above"]
    lines += ["%s | %s | %s | %s" % (q["what"], q["author"], q["licence"], q["page"]) for q in json.loads(LIST.read_text(encoding="utf-8"))["recordings"].values()]
    page.write_text(before.rstrip() + "\n\n" + "\n".join(lines) + "\n" + ("\n== " + after if after else ""), encoding="utf-8")
    print("\n".join(["%d files in %d cues, %d faults" % (len(jobs), len(names), len(bad))] + bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
