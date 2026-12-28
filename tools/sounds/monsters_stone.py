#!/usr/bin/env python3
"""Makes the sounds of the golems, the gargoyle, the walking tree and the elementals, and of blows on stone, iron, clay, ice and glass
(docs/design/voices.md "Things that have no throat") into game/Content/Rim3D/Sounds/cues/<Name>_<Kind>/<n>.wav, from free recordings of
real things. None of them has a voice: everything they say is said with what they are made of.

  python tools/sounds/monsters_stone.py --raw FOLDER [--only Tor,OldGrowth_Roar]

assets/sound_monsters_stone.json lists the recordings and pieces used, beside those of assets/sound_monsters.json and
assets/sound_monsters_hard.json. Laid together by monsters.py's Mix, in time with tools/monsters/acts_golem.py and acts_wing.py: a roar
swells from 0.2 s on, a death gives way at once and is on the ground 0.7 s later. <Name>_Break is the body coming apart in lumps
(game/Source/Rim3D/BodyShards.h), whenever that is. Needs ffmpeg, numpy and scipy. Same input, same files."""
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
from voices import RATE, band, envelope  # noqa: E402

LISTS = [v.ROOT / "assets" / f"sound_monsters{q}.json" for q in ("", "_hard", "_stone")]
CUES = v.ROOT / "data" / "defs" / "SoundCues" / "MonstersStone.json"
HEAD = "== The golems, the gargoyle, the walking tree and the elementals (made by tools/sounds/monsters_stone.py from assets/sound_monsters_stone.json) =="

# who: what it is called, how deep it is (slower than the recordings), how bright it may be
WHO = {"Tor": ("the Tor", 1.7, -4.0), "Firebox": ("the Firebox", 1.5, -2.0), "Hogshead": ("the Hogshead", 1.2, -3.0), "Slip": ("the Slip", 1.4, -6.0), "Gutterfiend": ("the Gutterfiend", 1.15, 0.0),
       "OldGrowth": ("the Old Growth", 2.0, -5.0), "Slagheart": ("the Slagheart", 1.4, -2.0), "Calving": ("the Calving", 1.5, 0.0), "Fulgurite": ("the Fulgurite", 1.0, 3.0)}
# kind: what the game must know of it, how many takes, longest seconds, loudness (dB of its loudest third)
EACH = {"Idle": (("shifts", 0.55, 45, 3), 4, 4.5, -21.0), "Hurt": (("is hit", 0.8, 80, 3), 5, 0.9, -13.5), "Effort": (("comes on", 0.7, 60, 3), 4, 0.8, -15.0), "Swing": (("swings", 0.75, 65, 3), 4, 0.7, -15.0),
        "Slam": (("brings it down", 0.95, 140, 4, 0), 4, 1.6, -11.5), "Roar": (("has seen you", 0.95, 260, 4, 0), 3, 2.6, -12.0), "Death": (("gives way", 0.95, 220, 4, 0), 3, 2.2, -13.0),
        "Break": (("comes apart", 1.0, 260, 4, 0), 3, 3.4, -11.5), "Step": (("steps", 0.55, 70, 3, 2), 7, 0.55, -18.0)}
KINDS = {f"{w}_{k}": (cue(f"{WHO[w][0]} {c[0]}", *c[1:]), *rest) for w in WHO for k, (c, *rest) in EACH.items() if not (w == "Slagheart" and k == "Step")}
KINDS["Gutterfiend_Flap"] = (cue("stone wings, one stroke of them", 0.7, 80, 3), 6, 0.6, -16.0)
KINDS.update({f"Hit_{q}": (cue(f"a blow on {q.lower()}", 0.8, 70, 2.5), 6, 0.6, -13.5) for q in ("Stone", "Iron", "Clay", "Ice", "Glass")})

# What each is made of, by what it has to say: something struck hard, something that breaks, something that drags or groans under the load, what runs
# through it all the while, and the small stuff that falls off.
STUFF = {
    "Tor": dict(hit=("slab",), breaks=("slab", "rubble"), drags=("grind",), runs=None, bits=("rubble",), weight=("thud", "fall")),
    "Firebox": dict(hit=("clang",), breaks=("clang",), drags=("iron",), runs=("blaze",), bits=("clang",), weight=("thud", "slab")),
    "Hogshead": dict(hit=("hollow", "knock"), breaks=("crack", "hollow"), drags=("creak",), runs=None, bits=("knock", "crack"), weight=("thud",)),
    "Slip": dict(hit=("mud",), breaks=("mud", "splash"), drags=("mud",), runs=("blub",), bits=("mud",), weight=("thud",)),
    "Gutterfiend": dict(hit=("slab", "chip"), breaks=("slab", "smash"), drags=("grind",), runs=None, bits=("chip", "rubble"), weight=("slab",)),
    "OldGrowth": dict(hit=("crack",), breaks=("crack",), drags=("groan", "creak"), runs=("leaves",), bits=("leaves", "crack"), weight=("thud", "fall")),
    "Slagheart": dict(hit=("slab", "whumph"), breaks=("slab", "whumph"), drags=("whumph",), runs=("blaze",), bits=("rubble",), weight=("thud",)),
    "Calving": dict(hit=("ice",), breaks=("ice", "floe"), drags=("iron", "grind"), runs=None, bits=("ice", "clink"), weight=("thud", "floe")),
    "Fulgurite": dict(hit=("pane", "clink"), breaks=("pane",), drags=("edge",), runs=("arc",), bits=("clink",), weight=("chip",)),
}


def low(m, at, db, seconds, start, end):
    """The ground under it: a push of air too low to be a note."""
    n = int(seconds * RATE)
    way = np.linspace(0, 1, n)
    f = start * (end / start) ** way
    m.put(np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-4.5 * way) + 0.3 * band(m.rng.normal(size=n), 40, 160) * np.exp(-5 * way), at, db, None)


def say(m, who, kind):
    r, deep, q = m.rng, WHO[who][1], STUFF[who]

    def any_of(part):
        return m.one(q[part][int(r.integers(len(q[part])))])

    def run(at, db, seconds, swell=0.3):
        if q["runs"]:
            m.put(any_of("runs"), at, db, min(deep, 1.6), longest=seconds, swell=swell)

    if kind == "Idle":
        for k in range(2):
            m.put(any_of("drags"), 0.3 + 2.0 * k + r.uniform(0, 0.8), -3 * k, deep * r.uniform(1.0, 1.25), hi=3500, longest=1.7, swell=0.25)
        for k in range(4):
            m.put(any_of("bits"), r.uniform(0.4, 3.9), -14 - r.uniform(0, 5), 1.0, longest=0.18)
        run(0.0, -9, 2.4, 0.6), run(2.0, -9, 2.4, 0.6)
    elif kind == "Hurt":
        m.put(any_of("hit"), 0.0, 0, deep * r.uniform(0.7, 0.9), longest=0.6)
        m.put(any_of("breaks"), 0.02, -5, deep * 0.7, longest=0.45)
        for k in range(3):
            m.put(any_of("bits"), 0.08 + 0.07 * k, -10 - 2 * k, 1.0, longest=0.15)
        run(0.0, -7, 0.6, 0.02)
    elif kind == "Effort":
        m.put(any_of("drags"), 0.0, 0, deep * 0.8, longest=0.6, swell=0.04)
        m.put(m.one("swoosh"), 0.02, -6, deep, lo=120)
        m.put(any_of("bits"), 0.05, -8, 1.0, longest=0.2)
        run(0.0, -3, 0.7, 0.05)
    elif kind == "Swing":
        m.put(m.one("swoosh"), 0.0, 0, 1.2 + 0.5 * deep)
        m.put(any_of("drags"), 0.0, -7, deep * 0.8, longest=0.45, swell=0.03)
        run(0.02, -2, 0.6, 0.12)
        if who == "OldGrowth":
            m.put(m.one("leaves"), 0.03, -6, 1.1, longest=0.6)
    elif kind == "Slam":
        low(m, 0.0, -1, 0.5, 78 / deep ** 0.4, 34)
        for part, db in (("weight", 0), ("hit", -1), ("breaks", -4)):
            m.put(any_of(part), 0.0, db, deep, longest=1.0)
        m.put(m.one("rubble"), 0.05, -9, 1.3, longest=0.8)
        for k in range(5):
            m.put(any_of("bits"), 0.10 + 0.5 * r.uniform() ** 1.4, -11 - 5 * r.uniform(), 1.0, longest=0.2)
        run(0.0, -4, 0.9, 0.02)
        if who == "Fulgurite":
            m.put(m.one("clap"), 0.0, -3, 0.6, longest=1.3)
    elif kind == "Roar":
        for k in range(3):
            m.put(any_of("drags"), 0.08 + 0.22 * k, -1 - 2 * k, deep * (1.35 - 0.2 * k), longest=2.0 - 0.3 * k, swell=0.3)
        for k in range(8):
            m.put(any_of("breaks"), 0.05 + 0.13 * k + r.uniform(0, 0.05), -9 + 5 * np.sin(np.pi * k / 7) - r.uniform(0, 3), deep * r.uniform(0.8, 1.1), longest=0.35)
        run(0.0, 1, 2.3, 0.7), run(0.3, -1, 2.0, 0.5)
        if who in ("Tor", "Slip", "OldGrowth", "Calving", "Gutterfiend"):  # what the ground does when that much leans on it; an animal slowed until it is none
            m.put(m.one("beast"), 0.12, -4, deep * 1.35, hi=1400, longest=2.1, swell=0.25)
        if who == "Tor":  # its fists together
            for at in (0.52, 0.86, 1.20):
                low(m, at, -1, 0.3, 70, 38), m.put(m.one("slab"), at, 0, 1.3, longest=0.4)
        if who == "Firebox":
            m.put(m.one("gong"), 0.15, -3, 1.6, longest=2.3, swell=0.4), m.put(m.one("steam"), 0.5, -4, 1.2, longest=1.6, swell=0.2)
        if who == "Fulgurite":
            m.put(m.one("clap"), 0.55, 0, 0.75, longest=1.8), m.put(m.one("chime"), 0.1, -8, 1.2, longest=1.8, swell=0.3)
    elif kind == "Death":
        for k in range(6):
            m.put(any_of("breaks"), 0.02 + 0.09 * k + r.uniform(0, 0.04), -5 - r.uniform(0, 4), deep * r.uniform(0.8, 1.1), longest=0.4)
        m.put(any_of("drags"), 0.0, -1, deep * 1.4, longest=1.1)
        low(m, 0.68, -2, 0.45, 70, 32)
        m.put(any_of("weight"), 0.68, 0, deep, longest=1.0)
        run(0.0, -4, 1.4, 0.05)
    elif kind == "Break":
        low(m, 0.0, -2, 0.5, 84 / deep ** 0.4, 32)
        for k, at in enumerate((0.0, 0.03, 0.11, 0.24, 0.41, 0.66)):
            m.put(any_of("breaks"), at, -1.2 * k, deep * r.uniform(0.75, 1.05), longest=1.2)
        m.put(any_of("weight"), 0.04, -2, deep, longest=1.2)
        for k in range(18):
            m.put(any_of("bits"), 0.15 + 2.2 * r.uniform() ** 1.7, -8 - 9 * r.uniform(), r.uniform(0.9, 1.4), longest=0.35)
        run(0.0, -2, 2.2, 0.02)
        if who == "Firebox":  # the pressure goes first, and one plate rings longest
            m.put(m.one("steam"), 0.0, -1, 1.1, longest=1.9), m.put(m.one("gong"), 0.35, -6, 1.3, longest=2.6)
        if who == "Hogshead":  # hoops, rolling away
            for k in range(8):
                m.put(m.one("clang"), 0.5 + 1.6 * (1 - 0.78 ** k), -8 - 1.5 * k, 0.7, longest=0.25)
        if who == "Fulgurite":
            m.put(m.one("clap"), 0.0, -1, 0.7, longest=1.6)
        if who == "Slip":
            for k in range(5):
                m.put(m.one("mud"), 0.4 + 0.3 * k, -6 - 2 * k, 1.5, longest=0.6)
    elif kind == "Step":
        m.put(any_of("weight"), 0.0, 0, deep * 0.9, longest=0.35)
        m.put(any_of("hit"), 0.0, -5, deep * 0.8, longest=0.3)
        m.put(any_of("bits"), 0.05, -13, 1.0, longest=0.15)
    elif kind == "Flap":
        m.put(m.one("wing"), 0.0, 0, r.uniform(1.6, 2.0), longest=0.5)
        m.put(m.one("swoosh"), 0.0, -5, 1.8), m.put(m.one("grind"), 0.0, -11, 0.8, longest=0.3)


def struck(m, kind):
    r = m.rng
    group, under = {"Stone": ("slab", "chip"), "Iron": ("clang", "knock"), "Clay": ("mud", "thud"), "Ice": ("ice", "clink"), "Glass": ("pane", "clink")}[kind]
    m.put(m.one(group), 0.0, 0, r.uniform(0.8, 1.05), longest=0.45)
    m.put(m.one(under), 0.0, -5, 1.0, longest=0.2)
    m.put(m.one("thud"), 0.0, -7, 0.9, longest=0.16)


def takes():
    """All three lists as one, and of the recordings only what can be asked for here."""
    lists = [json.loads(p.read_text(encoding="utf-8")) for p in LISTS]
    groups = {g: q for one in lists for g, q in one["takes"].items()}
    need = {g for q in STUFF.values() for part in q.values() for g in part or ()} | {"swoosh", "leaves", "rubble", "slab", "clap", "beast", "gong", "steam", "chime", "clang", "mud", "wing", "grind", "thud", "pane", "ice", "clink", "chip", "knock"}
    ours = {t["from"] for g in need for t in groups[g]}
    return {"recordings": {k: q for one in lists for k, q in one["recordings"].items() if k in ours}, "takes": groups}


class Mix(ms.Mix):
    def __init__(self, raw, name, number):
        super().__init__(raw, name, number)
        self.takes = takes()


def make(raw, name, number):
    _, _, seconds, loud = KINDS[name]
    who, kind = name.split("_")
    m = Mix(raw, name, number)
    struck(m, kind) if who == "Hit" else say(m, who, kind)
    e = envelope(m.out, 20)
    x = m.out[:min(np.nonzero(e > e.max() * 0.004)[0][-1] + 1, int(seconds * RATE))]
    x = v.settle(x, v.db(envelope(x, 25)[-1] / envelope(x, 25).max()))
    if kind != "Step" and who != "Hit":
        x = v.room(x, m.rng, wet=0.10)
    x = v.warm(x, WHO[who][2] if who in WHO else 2.0)
    tail = len(x) // 3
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
        bad = [line for lines in pool.map(job, jobs, chunksize=8) for line in lines]
    rows = [{"defName": n, **c, "loop": False, "tone": {"wave": "saw", "hz": 70, "seconds": 0.3}} for n, (c, *_) in KINDS.items()]
    CUES.write_text("[\n" + ",\n".join("  " + json.dumps(q, ensure_ascii=False) for q in rows) + "\n]\n", encoding="utf-8")
    page = v.SOUNDS / "CREDITS.txt"
    before, _, after = page.read_text(encoding="utf-8").partition(HEAD)
    _, _, after = after.partition("\n== ")
    lines = [HEAD, "cues/%s/*.wav, cues/Hit_Stone|Hit_Iron|Hit_Clay|Hit_Ice|Hit_Glass/*.wav | cut, slowed and layered from the recordings" % "/*.wav, cues/".join(w + "_*" for w in WHO),
             "below (Freesound, through the FSD50K data set, E. Fonseca et al., https://zenodo.org/records/4060432) and from those of the other monsters above"]
    lines += ["%s | %s | %s | %s" % (q["what"], q["author"], q["licence"], q["page"]) for q in json.loads(LISTS[2].read_text(encoding="utf-8"))["recordings"].values()]
    page.write_text(before.rstrip() + "\n\n" + "\n".join(lines) + "\n" + ("\n== " + after if after else ""), encoding="utf-8")
    print("\n".join(["%d files in %d cues, %d faults" % (len(jobs), len(names), len(bad))] + bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
