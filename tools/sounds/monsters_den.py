#!/usr/bin/env python3
"""Makes the sounds of the spiders, mimics, slimes and mindleeches (docs/design/voices.md "Down below") into
game/Content/Rim3D/Sounds/cues/<Name>_<Kind>/<n>.wav, from the free recordings the other monsters are made of (assets/sound_monsters.json,
assets/sound_monsters_hard.json) and the people of the races' voices.

  python tools/sounds/monsters_den.py --raw FOLDER [--only Spider,Leech_Blast]

Laid together by monsters.py's Mix, in time with tools/monsters/acts_den.py and acts_leech.py. Needs ffmpeg, numpy and scipy. Same input, same files."""
import argparse
import json
import shutil
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import monsters_hard as mh  # noqa: E402
import voices as v  # noqa: E402
from monsters import cue, wind_in  # noqa: E402
from monsters_float import hum  # noqa: E402
from voices import RATE, envelope  # noqa: E402

CUES = v.ROOT / "data" / "defs" / "SoundCues" / "MonstersDen.json"
HEAD = "== The spiders, mimics, slimes and mindleeches (made by tools/sounds/monsters_den.py) =="
USED = ("knock", "creak", "crack", "bones", "snapbone", "tap", "flap", "gas", "growl", "elk", "gasp", "breath", "cough", "bubbles", "wet", "surf", "splash", "plunge", "thud", "swoosh", "fall",
        "clink", "leaves", "whip", "chip", "groan")

# cue: what the game must know of it, how many takes, longest seconds, loudness (dB of its loudest third)
KINDS = {
    "Spider_Idle": (cue("the spider shifts its feet", 0.45, 40, 2), 5, 3.4, -21.5),
    "Spider_Hurt": (cue("the spider is hit", 0.8, 70, 2.5), 6, 0.6, -13.5),
    "Spider_Effort": (cue("the spider comes on", 0.7, 55, 2), 5, 0.6, -15.5),
    "Spider_Bite": (cue("both fangs go in", 0.8, 50, 2), 5, 0.4, -13.5),
    "Spider_Rake": (cue("a leg like a rake", 0.7, 50, 2), 4, 0.5, -15.0),
    "Spider_Leap": (cue("the spider leaves the ground", 0.75, 60, 2), 4, 0.6, -15.5),
    "Spider_Roar": (cue("the spider stands up at you", 0.95, 160, 3, 0), 3, 2.1, -12.5),
    "Spider_Curl": (cue("its legs draw in", 0.7, 60, 2), 3, 2.2, -17.0),
    "Spider_Death": (cue("the spider comes down", 0.9, 130, 3, 0), 4, 1.8, -13.5),
    "Spider_Step": (cue("a claw on the ground", 0.35, 40, 1.5, 2), 10, 0.12, -22.0),
    "Mimic_Idle": (cue("the chest breathes", 0.5, 40, 2), 5, 4.0, -20.5),
    "Mimic_Spring": (cue("it was never a chest", 0.95, 110, 3, 0), 4, 1.1, -12.0),
    "Mimic_Hurt": (cue("the mimic is hit", 0.8, 80, 2.5), 6, 0.7, -13.5),
    "Mimic_Effort": (cue("the mimic comes on", 0.7, 60, 2), 5, 0.6, -15.0),
    "Mimic_Snap": (cue("the lid comes down", 0.9, 80, 2.5), 5, 0.5, -12.0),
    "Mimic_Lash": (cue("the tongue goes out", 0.8, 60, 2), 4, 0.6, -14.5),
    "Mimic_Slam": (cue("a full chest, dropped", 0.9, 90, 3), 4, 0.9, -12.0),
    "Mimic_Chew": (cue("the mimic chews", 0.85, 60, 2), 5, 0.6, -13.0),
    "Mimic_Spit": (cue("it has had enough", 0.85, 70, 2.5), 3, 0.8, -13.5),
    "Mimic_Roar": (cue("the mimic shows you all of it", 0.95, 200, 3.5, 0), 3, 2.2, -12.0),
    "Mimic_Death": (cue("the mimic falls open", 0.95, 170, 3, 0), 3, 2.9, -13.0),
    "Mimic_Step": (cue("a bare hand on the floor", 0.4, 45, 1.5, 2), 8, 0.22, -20.0),
    "Slime_Idle": (cue("the slime settles", 0.45, 40, 2), 5, 4.0, -21.0),
    "Slime_Hurt": (cue("the slime is hit", 0.75, 60, 2), 6, 0.6, -14.0),
    "Slime_Effort": (cue("the slime gathers itself", 0.7, 50, 2), 4, 0.7, -15.5),
    "Slime_Ooze": (cue("the slime moves over", 0.45, 45, 2, 2), 8, 0.8, -20.0),
    "Slime_Slap": (cue("all of it lands", 0.9, 80, 2.5), 5, 0.8, -12.0),
    "Slime_Lash": (cue("an arm of it goes out", 0.7, 55, 2), 4, 0.5, -15.0),
    "Slime_Gulp": (cue("the slime shuts behind somebody", 0.9, 70, 2.5), 3, 1.0, -13.0),
    "Slime_Churn": (cue("somebody goes round in there", 0.75, 50, 2), 4, 1.5, -16.0),
    "Slime_Spit": (cue("the slime lets go", 0.85, 60, 2.5), 3, 0.8, -13.5),
    "Slime_Roar": (cue("the slime stands up", 0.9, 120, 3, 0), 3, 2.3, -13.5),
    "Slime_Death": (cue("the slime runs out", 0.9, 110, 3, 0), 3, 3.6, -14.0),
    "Leech_Idle": (cue("the mindleech listens", 0.5, 45, 2), 5, 4.6, -21.0),
    "Leech_Hurt": (cue("the mindleech is hit", 0.8, 80, 2.5), 5, 0.9, -13.5),
    "Leech_Effort": (cue("the mindleech comes on", 0.65, 50, 2), 4, 0.7, -16.0),
    "Leech_Swing": (cue("a sleeve and what is in it", 0.7, 45, 2), 4, 0.5, -16.0),
    "Leech_Whip": (cue("the feelers strike", 0.8, 55, 2), 4, 0.6, -14.0),
    "Leech_Draw": (cue("it takes hold of a thought", 0.8, 90, 3), 3, 0.7, -16.0),
    "Leech_Blast": (cue("a thought that isn't yours", 1.0, 180, 4, 0), 4, 1.6, -11.5),
    "Leech_Latch": (cue("suckers", 0.85, 45, 2), 4, 0.7, -14.5),
    "Leech_Drink": (cue("the mindleech drinks", 0.85, 45, 2), 4, 0.6, -14.5),
    "Leech_Roar": (cue("everybody hears it", 1.0, 260, 5, 0), 3, 2.0, -12.0),
    "Leech_Cloth": (cue("a robe with less and less in it", 0.6, 45, 2), 3, 1.0, -18.0),
    "Leech_Death": (cue("the mindleech folds", 0.95, 170, 3.5, 0), 3, 3.0, -13.5),
    "Leech_Step": (cue("a hem over the floor", 0.25, 30, 1.5, 2), 8, 0.35, -25.0),
}


def spider(m, kind):
    r = m.rng
    ticks = lambda at, n, gap, db: [m.put(m.one("tap" if k % 3 else "chip"), at + gap * k + r.uniform(0, gap * 0.5), db - r.uniform(0, 5), r.uniform(0.45, 0.8), lo=700, longest=0.07) for k in range(n)]
    hiss = lambda at, db, long, swell: m.put(v.rough(m.one("gas"), 0.8, r), at, db, r.uniform(0.75, 0.95), lo=900, hi=7500, longest=long, swell=swell)
    if kind == "Idle":  # hard small feet, one after another, and hairs drawn over a jaw
        for k in range(3):
            ticks(0.1 + 1.1 * k + r.uniform(0, 0.4), int(r.integers(3, 7)), 0.055, -3)
        m.put(m.one("leaves"), r.uniform(0.6, 1.8), -12, 0.6, lo=1500, longest=0.7, swell=0.1)
        m.put(m.one("wet"), r.uniform(0.3, 2.4), -12, 0.6, longest=0.15)
    elif kind == "Hurt":
        m.put(m.one("bones"), 0.0, -1, 0.8, longest=0.3)
        m.put(m.one("wet"), 0.01, -3, 0.8, longest=0.3)
        hiss(0.03, 0, 0.45, 0.01)
        m.put(v.rough(m.one("gasp"), 1.0, r), 0.02, -5, 0.6, lo=900, longest=0.3)
    elif kind == "Effort":
        hiss(0.0, 0, 0.5, 0.08)
        ticks(0.0, 7, 0.04, -5)
    elif kind == "Bite":
        for k in range(2):
            m.put(m.one("snapbone"), 0.018 * k, -2 * k, 1.1, longest=0.14)
        m.put(m.one("wet"), 0.02, 0, 0.85, longest=0.3)
        m.put(m.one("thud"), 0.0, -5, 0.7, longest=0.1)
    elif kind == "Rake":
        m.put(m.one("swoosh"), 0.0, 0, 1.1)
        m.put(m.one("leaves"), 0.05, -6, 0.6, lo=1200, longest=0.3)
        ticks(0.14, 4, 0.03, -5)
    elif kind == "Leap":
        ticks(0.0, 8, 0.012, -2)
        m.put(m.one("swoosh"), 0.04, 0, 1.5)
        hiss(0.05, -6, 0.4, 0.05)
    elif kind == "Roar":  # no throat: its jaws are rubbed on its legs, and all its breath goes through eight small holes
        for k in range(46):
            m.put(m.one("chip" if k % 2 else "tap"), 0.05 + 0.033 * k + r.uniform(0, 0.012), -7 + 6 * np.sin(np.pi * k / 46) - r.uniform(0, 4), r.uniform(0.5, 0.9), lo=600, longest=0.05)
        hiss(0.05, 1, 1.8, 0.25)
        m.put(v.rough(m.one("growl"), 1.0, r), 0.10, -5, 0.8, lo=300, hi=3500, longest=1.5, swell=0.2)
        m.put(m.one("leaves"), 0.1, -8, 0.7, lo=1500, longest=1.6, swell=0.3)
    elif kind == "Curl":
        for k in range(8):
            m.put(m.one("creak"), 0.10 + 0.20 * k + r.uniform(0, 0.08), -4 - k * 0.8, r.uniform(0.7, 1.0), hi=3500, longest=0.35, swell=0.05)
        ticks(0.3, 9, 0.17, -6)
    elif kind == "Death":
        hiss(0.0, 1, 1.4, 0.02)
        m.put(m.one("thud"), 0.32, 1, 1.0, longest=0.35)
        m.put(m.one("bones"), 0.33, -4, 0.9, longest=0.4)
        ticks(0.36, 10, 0.05, -5)
    elif kind == "Step":
        m.put(m.one("tap"), 0.0, 0, r.uniform(0.4, 0.6), lo=500, longest=0.05)
        m.put(m.one("chip"), 0.006, -7, 0.8, lo=1500, longest=0.04)


def mimic(m, kind):
    r = m.rng
    lick = lambda at, db: m.put(m.one("wet"), at, db, r.uniform(0.8, 1.1), longest=0.35)
    lid = lambda at, db: (m.put(m.one("knock"), at, db, r.uniform(1.2, 1.5), longest=0.22), m.put(m.one("thud"), at, db - 2, 0.9, longest=0.2))
    if kind == "Idle":  # a hinge, a breath, and something licked
        m.put(m.one("creak"), 0.1, -5, 1.4, hi=3500, longest=1.2, swell=0.2)
        m.put(v.rough(wind_in(m.one("breath"), 1.0), 0.6, r), 0.3, -2, r.uniform(1.7, 2.0), hi=2600, longest=1.5)
        m.put(v.rough(m.one("breath"), 0.6, r), 1.9, -3, r.uniform(1.8, 2.2), hi=2200, longest=1.6, swell=0.15)
        for k in range(3):
            lick(r.uniform(0.4, 3.4), -8)
        m.put(m.one("growl"), 1.9, -10, 2.0, hi=800, longest=1.4, swell=0.5)
    elif kind == "Spring":  # boards crack, the lid flies back, and the rest is all mouth
        m.put(m.one("crack"), 0.0, 0, 1.0, longest=0.3)
        m.put(m.one("creak"), 0.02, -3, 0.6, longest=0.3)
        lid(0.12, 0)
        m.put(v.rough(m.one("growl"), 0.9, r), 0.10, 1, 1.2, hi=3500, longest=0.9, swell=0.04)
        m.put(m.one("clink"), 0.13, -10, 0.8, longest=0.3)
        lick(0.18, -2), lick(0.4, -6)
    elif kind == "Hurt":
        m.put(m.one("knock"), 0.0, -1, 1.1, longest=0.2)
        m.put(m.one("crack"), 0.01, -4, 0.9, longest=0.2)
        m.put(v.rough(m.one("cough"), 0.8, r), 0.02, 0, r.uniform(1.5, 1.8), longest=0.55)
        lick(0.05, -5)
    elif kind == "Effort":
        m.put(v.rough(m.one("growl"), 0.7, r), 0.0, 0, 1.2, hi=2600, longest=0.5, swell=0.05)
        m.put(m.one("creak"), 0.05, -5, 0.8, longest=0.4)
        lick(0.08, -6)
    elif kind == "Snap":
        lid(0.0, 1)
        for k in range(6):
            m.put(m.one("snapbone"), 0.004 * k + r.uniform(0, 0.01), -2 - 1.2 * k, r.uniform(1.0, 1.5), longest=0.14)
        lick(0.02, -4)
        m.put(m.one("clink"), 0.02, -11, 0.7, longest=0.25)
    elif kind == "Lash":
        m.put(m.one("whip"), 0.10, -2, 1.5, longest=0.35)
        m.put(m.one("swoosh"), 0.02, 0, 1.4)
        lick(0.0, -3), lick(0.22, -1)
    elif kind == "Slam":
        lid(0.0, 2)
        m.put(m.one("fall"), 0.0, -3, 1.0, longest=0.8)
        for k in range(6):
            m.put(m.one("clink"), 0.03 + 0.05 * k + r.uniform(0, 0.03), -9 - k, r.uniform(0.7, 1.0), longest=0.2)
        m.put(m.one("creak"), 0.05, -6, 0.8, longest=0.5)
    elif kind == "Chew":
        for k in range(4):
            m.put(m.one("bones"), 0.05 * k + r.uniform(0, 0.03), -1 - 2 * k, r.uniform(0.9, 1.2), longest=0.25)
        m.put(m.one("knock"), 0.0, -3, 1.4, longest=0.2)
        lick(0.04, 0), lick(0.25, -3)
    elif kind == "Spit":
        m.put(v.rough(m.one("cough"), 0.7, r), 0.0, 1, 1.8, longest=0.7)
        m.put(m.one("splash"), 0.06, -4, 0.9, longest=0.4)
        lick(0.05, -2)
    elif kind == "Roar":
        m.put(wind_in(m.one("gasp"), 0.4), 0.0, -4, 1.4, hi=4000, longest=0.3)
        for k in range(2):
            m.put(v.rough(m.throat("male", "Anger"), 1.0, r), 0.25 + 0.03 * k, -2 - 2 * k, (1.7, 2.1)[k], hi=3500, longest=1.6, swell=0.05)
        m.put(v.rough(m.one("growl"), 0.9, r), 0.22, 1, 1.35, longest=1.7, swell=0.06)
        for k in range(5):
            m.put(m.one("knock"), 0.35 + 0.22 * k + r.uniform(0, 0.05), -7, 1.4, longest=0.2)
        m.put(m.one("creak"), 0.3, -7, 1.0, longest=1.2)
        lick(0.5, -7), lick(1.1, -7)
    elif kind == "Death":
        m.put(v.rough(m.throat("male", "Pain"), 1.0, r), 0.0, 0, 1.9, hi=3000, longest=0.8)
        lid(0.60, 2)
        m.put(m.one("fall"), 0.60, -2, 1.1, longest=0.9)
        m.put(m.one("creak"), 0.75, -5, 1.6, longest=1.0, swell=0.1)
        for k in range(9):
            m.put(m.one("clink"), 0.65 + 0.7 * r.uniform() ** 1.4, -11 - 4 * r.uniform(), r.uniform(0.8, 1.1), longest=0.25)
        m.put(v.rough(m.one("breath"), 0.8, r), 1.2, -5, 2.2, hi=2400, longest=1.6, swell=0.1)
        lick(1.3, -7), lick(1.9, -10)
    elif kind == "Step":
        m.put(m.one("thud"), 0.0, 0, 0.6, hi=2500, longest=0.1)
        m.put(m.one("wet"), 0.0, -7, 0.6, longest=0.09)


def slime(m, kind):
    r = m.rng
    glop = lambda at, db, slow=1.3, long=0.5: m.put(m.one("wet"), at, db, slow * r.uniform(0.9, 1.1), hi=4000, longest=long)
    blub = lambda at, db, slow=1.6, long=0.8, swell=0.05: m.put(m.one("bubbles"), at, db, slow * r.uniform(0.9, 1.15), hi=2600, longest=long, swell=swell)
    if kind == "Idle":
        for k in range(3):
            blub(0.2 + 1.2 * k + r.uniform(0, 0.4), -3 - 2 * k, 2.0, 1.0, 0.25)
        glop(r.uniform(0.4, 2.8), -7, 1.7)
    elif kind == "Hurt":
        glop(0.0, 0, 0.9, 0.35), glop(0.03, -2, 1.3, 0.4)
        m.put(m.one("splash"), 0.0, -7, 1.1, hi=3500, longest=0.3)
    elif kind == "Effort":
        blub(0.0, 0, 1.2, 0.6, 0.15), glop(0.1, -2, 1.6)
    elif kind == "Ooze":
        glop(0.0, 0, 1.9, 0.6), blub(0.1, -7, 1.7, 0.5)
        m.put(m.one("surf"), 0.0, -9, 0.7, hi=1600, longest=0.7, swell=0.3)
    elif kind == "Slap":
        m.put(m.one("thud"), 0.0, 1, 1.3, hi=1800, longest=0.4)
        m.put(m.one("splash"), 0.0, -2, 1.4, hi=4500, longest=0.6)
        glop(0.0, 0, 1.0, 0.5), glop(0.09, -4, 1.4), blub(0.2, -8)
    elif kind == "Lash":
        m.put(m.one("swoosh"), 0.0, 0, 1.6, hi=3000)
        glop(0.02, -1, 1.2), glop(0.2, -4, 0.9, 0.3)
    elif kind == "Gulp":
        m.put(m.one("plunge"), 0.0, 0, 1.4, hi=3500, longest=0.8)
        glop(0.0, -1, 1.7, 0.7), blub(0.25, -3, 1.3, 0.7)
        m.put(m.one("thud"), 0.02, -5, 1.6, hi=900, longest=0.4)
    elif kind == "Churn":
        for k in range(3):
            blub(0.35 * k, -1 - k, 1.4, 0.9, 0.1)
        glop(0.3, -5, 1.8), glop(0.9, -6, 1.8)
    elif kind == "Spit":
        m.put(m.one("splash"), 0.03, -1, 1.2, longest=0.5)
        glop(0.0, 0, 1.2, 0.5), blub(0.0, -4, 0.9, 0.5)
        m.put(m.one("thud"), 0.05, -5, 1.2, longest=0.2)
    elif kind == "Roar":  # nothing to shout with: air is let go all the way up
        for k in range(6):
            blub(0.05 + 0.25 * k, -4 + 3 * np.sin(np.pi * k / 6), 1.9 - 0.15 * k, 0.9, 0.08)
        m.put(v.rough(m.one("growl"), 1.0, r), 0.1, -3, 2.6, hi=700, longest=1.8, swell=0.4)
        hum(m, 0.1, -9, 1.7, 40, 58, 0.9, 0.4)
        glop(1.75, 0, 1.0, 0.5)
        m.put(m.one("splash"), 1.75, -5, 1.4, longest=0.5)
    elif kind == "Death":
        glop(0.0, -1, 1.2), blub(0.05, 0, 1.6, 1.0)
        m.put(m.one("splash"), 0.45, 0, 1.7, longest=1.0)
        m.put(m.one("surf"), 0.45, -6, 1.0, hi=2600, longest=2.0, swell=0.1)
        for k in range(4):
            blub(0.9 + 0.55 * k, -5 - 2.5 * k, 1.5, 0.8)
        for k in range(5):
            m.put(m.one("bones"), 0.9 + 0.22 * k + r.uniform(0, 0.1), -11, 1.0, longest=0.2)


def leech(m, kind):
    r = m.rng
    suck = lambda at, db, slow=0.6: m.put(m.one("wet")[:RATE // 9], at, db, slow * r.uniform(0.9, 1.15), lo=350, longest=0.12)
    cloth = lambda at, db, long=0.5: m.put(m.one("flap"), at, db, r.uniform(0.9, 1.2), hi=3500, longest=long)

    def many(at, db, long, slow, swell):
        """Everybody's own voice, turned round, close: no word of it can be made out."""
        for k in range(3):
            m.put(v.rough(m.throat("female" if k % 2 else "male", "whisper"), 0.3, r), at + 0.05 * k, db - 1.5 * k, slow * (1 + 0.16 * k), lo=250, hi=5000, longest=long, swell=swell)
    if kind == "Idle":
        many(0.3, -4, 2.6, 1.3, 1.0)
        m.put(v.rough(wind_in(m.one("breath"), 1.0), 0.5, r), 0.2, -4, 1.7, hi=2600, longest=1.5)
        m.put(v.rough(m.one("breath"), 0.5, r), 2.2, -5, 1.9, hi=2200, longest=1.6, swell=0.2)
        for _ in range(6):
            suck(r.uniform(0.2, 4.2), -9)
    elif kind == "Hurt":
        m.put(m.one("wet"), 0.0, -2, 0.9, longest=0.3)
        m.put(v.rough(m.throat("female", "Pain"), 1.0, r), 0.02, 0, r.uniform(1.45, 1.7), lo=200, longest=0.7)
        m.put(v.rough(m.one("gasp"), 0.8, r), 0.02, -4, 1.3, longest=0.5)
        for k in range(4):
            suck(0.06 + 0.05 * k, -6)
    elif kind == "Effort":
        m.put(v.rough(m.one("gasp"), 0.6, r), 0.0, 0, 1.4, longest=0.5)
        cloth(0.02, -3), suck(0.15, -5), suck(0.25, -6)
    elif kind == "Swing":
        cloth(0.0, 0, 0.45)
        m.put(m.one("swoosh"), 0.03, -1, 1.1)
    elif kind == "Whip":
        for k in range(4):
            m.put(m.one("whip"), 0.02 + 0.025 * k, -2 - k, r.uniform(1.0, 1.4), longest=0.2)
            suck(0.10 + 0.03 * k, -1 - k)
        cloth(0.0, -5)
    elif kind == "Draw":
        many(0.0, 0, 0.65, 0.8, 0.6)
        hum(m, 0.0, -3, 0.62, 90, 420, 0.5, 0.6)
        m.put(wind_in(m.one("gasp"), 0.6), 0.0, -2, 1.2, longest=0.6)
    elif kind == "Blast":  # felt before it is heard; then the ears ring
        m.put(m.one("thud"), 0.0, 3, 2.4, hi=500, longest=0.8)
        hum(m, 0.0, 1, 1.0, 260, 48, 0.9, 0.005)
        many(0.02, 0, 0.9, 0.7, 0.01)
        m.put(v.rough(m.throat("female", "Pain"), 1.0, r), 0.02, -3, 2.1, longest=0.9, swell=0.02)
        n = int(1.3 * RATE)
        ring = np.sin(2 * np.pi * np.cumsum(np.full(n, 3150.0) * (1 + 0.002 * v.flutter(n, 5, r))) / RATE) * np.exp(-np.linspace(0, 4.5, n))
        m.put(ring, 0.08, -17, 0, swell=0.05)
    elif kind == "Latch":
        for k in range(9):
            suck(0.02 + 0.045 * k + r.uniform(0, 0.02), -1 - 0.8 * k, 0.7)
        m.put(m.one("wet"), 0.05, -2, 1.0, longest=0.4)
        m.put(m.one("gasp"), 0.0, -8, 1.0, longest=0.4)
    elif kind == "Drink":
        m.put(m.one("bubbles"), 0.0, -1, 0.9, hi=3000, longest=0.45, swell=0.03)
        m.put(wind_in(m.one("wet"), 0.35), 0.02, 0, 1.2, longest=0.35)
        suck(0.36, -1, 0.8)
    elif kind == "Roar":  # it says nothing aloud
        for k in range(2):
            many(0.0 + 0.3 * k, -1, 1.5, 0.75 + 0.5 * k, 0.15)
        hum(m, 0.0, 0, 1.8, 52, 66, 1.0, 0.12)
        hum(m, 0.05, -7, 1.7, 311, 330, 0.9, 0.3)
        m.put(v.rough(m.one("elk"), 1.0, r), 0.05, -6, 2.0, longest=1.6, swell=0.2)
        m.put(m.one("thud"), 0.0, -1, 2.4, hi=400, longest=0.9)
    elif kind == "Cloth":
        cloth(0.0, 0, 0.6), cloth(0.25, -3, 0.6)
        m.put(m.one("leaves"), 0.05, -10, 1.4, hi=2500, longest=0.8, swell=0.2)
    elif kind == "Death":
        m.put(v.rough(m.throat("female", "Pain"), 1.0, r), 0.0, 0, 1.9, longest=1.0)
        many(0.1, -3, 1.6, 1.0, 0.05)
        hum(m, 0.0, -5, 1.3, 210, 38, 0.9, 0.02)
        cloth(0.65, -3, 0.6)
        m.put(m.one("thud"), 1.52, 1, 1.1, longest=0.4)
        m.put(m.one("wet"), 1.54, -4, 1.1, longest=0.4)
        m.put(v.rough(m.one("breath"), 0.7, r), 1.8, -7, 2.0, hi=2200, longest=1.1, swell=0.1)
        for k in range(6):
            suck(1.7 + 0.17 * k, -8 - k)
    elif kind == "Step":
        m.put(m.one("leaves"), 0.0, 0, 1.5, hi=1800, longest=0.3, swell=0.1)
        cloth(0.0, -4, 0.25)


MAKE = {"Spider": spider, "Mimic": mimic, "Slime": slime, "Leech": leech}


def takes():
    lists = [json.loads(p.read_text(encoding="utf-8")) for p in (mh.ms.LIST, mh.LIST)]
    people = json.loads(v.LIST.read_text(encoding="utf-8"))
    ours = {t["from"] for q in lists for g in q["takes"] if g in USED for t in q["takes"][g]}
    cries = {t["from"] for sex in ("male", "female") for kind in ("Anger", "Pain") for t in people["human"][sex][kind]} | {t["from"] for t in people["extra"]["whisper"]}
    return {"recordings": {k: q for d in (*lists, people) for k, q in d["recordings"].items() if k in ours | cries}}


def make(raw, name, number):
    _, _, seconds, loud = KINDS[name]
    who, kind = name.split("_")
    m = mh.Mix(raw, name, number)
    MAKE[who](m, kind)
    e = envelope(m.out, 20)
    x = m.out[:min(np.nonzero(e > e.max() * 0.004)[0][-1] + 1, int(seconds * RATE))]
    x = v.settle(x, v.db(envelope(x, 25)[-1] / envelope(x, 25).max()))
    if kind not in ("Step", "Ooze"):
        x = v.room(x, m.rng, wet=0.20 if who == "Leech" else 0.10)
    x = v.warm(x, {"Spider": 2.0, "Mimic": -2.0, "Slime": -3.0, "Leech": -1.0}[who])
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
    lines = [HEAD, "cues/Spider_*/*.wav, cues/Mimic_*/*.wav, cues/Slime_*/*.wav, cues/Leech_*/*.wav | cut, slowed and layered from the recordings listed",
             "with the five other monsters above and from the people listed with the races' voices"]
    page.write_text(before.rstrip() + "\n\n" + "\n".join(lines) + "\n" + ("\n== " + after if after else ""), encoding="utf-8")
    print("\n".join(["%d files in %d cues, %d faults" % (len(jobs), len(names), len(bad))] + bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
