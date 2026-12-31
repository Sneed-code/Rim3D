#!/usr/bin/env python3
"""Makes the sounds of the Porch Light, the Cradle and the Undertow (docs/design/voices.md "The other three monsters") into
game/Content/Rim3D/Sounds/cues/<Monster>_<Kind>/<n>.wav, from free recordings of real things and people.

  python tools/sounds/monsters.py --raw FOLDER                     fetch what FOLDER lacks, make everything, rewrite cues and credits
  python tools/sounds/monsters.py --raw FOLDER --only Undertow,Cradle_Roar

assets/sound_monsters.json lists the recordings and the pieces used of them. Every sound is laid together from such pieces, by the rule for
its kind below, in time with the movement it belongs to (tools/monsters/acts.py). The sounds are in Git; run this only to change them.
Needs ffmpeg, numpy and scipy. Same input, same files."""
import argparse, json, shutil, sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import voices as v  # noqa: E402
from voices import RATE, band, envelope, stretch  # noqa: E402

LIST = v.ROOT / "assets" / "sound_monsters.json"
CUES = v.ROOT / "data" / "defs" / "SoundCues" / "Monsters.json"
HEAD = "== The three other monsters (made by tools/sounds/monsters.py from assets/sound_monsters.json) =="


def cue(label, volume, range_, near, priority=1):
    return {"label": label, "volume": volume, "range": range_, "near": near, "priority": priority}


# cue: what the game must know of it, how many takes, longest seconds, loudness (dB of its loudest third)
KINDS = {
    "PorchLight_Idle": (cue("the Porch Light stands and creaks", 0.5, 45, 2.5), 4, 5.0, -21.0),
    "PorchLight_Knock": (cue("the Porch Light knocks", 0.75, 90, 3), 4, 0.5, -15.0),
    "PorchLight_Out": (cue("the Porch Light goes dark", 0.7, 60, 2.5), 3, 0.7, -16.0),
    "PorchLight_Shut": (cue("the lantern shuts on somebody", 0.85, 70, 2.5), 3, 0.8, -13.5),
    "PorchLight_Hurt": (cue("the Porch Light is hit", 0.8, 90, 3), 5, 0.9, -13.5),
    "PorchLight_Effort": (cue("the Porch Light strikes", 0.7, 60, 2.5), 4, 0.8, -15.0),
    "PorchLight_Roar": (cue("the Porch Light opens", 0.95, 250, 4, 0), 3, 2.6, -12.5),
    "PorchLight_Death": (cue("the Porch Light comes down", 0.95, 250, 4, 0), 3, 4.2, -13.5),
    "PorchLight_Step": (cue("the Porch Light steps", 0.45, 45, 2, 2), 5, 0.4, -18.0),
    "Cradle_Idle": (cue("the Cradle shushes", 0.55, 45, 2.5), 4, 5.0, -20.0),
    "Cradle_Hurt": (cue("the Cradle is hit", 0.8, 90, 3), 5, 1.1, -13.5),
    "Cradle_Effort": (cue("the Cradle reaches", 0.7, 60, 2.5), 4, 0.8, -15.0),
    "Cradle_Shut": (cue("the ribs shut", 0.9, 80, 3), 3, 1.2, -13.0),
    "Cradle_Roar": (cue("every bell in the Cradle", 0.95, 280, 4, 0), 3, 2.6, -12.5),
    "Cradle_Death": (cue("the Cradle lies down", 0.95, 250, 4, 0), 3, 4.4, -13.5),
    "Cradle_Step": (cue("the Cradle steps", 0.4, 40, 2, 2), 6, 0.3, -19.0),
    "Undertow_Idle": (cue("the Undertow breathes", 0.6, 50, 2.5), 4, 5.0, -20.0),
    "Undertow_Hurt": (cue("the Undertow is hit", 0.8, 90, 3), 5, 1.0, -13.5),
    "Undertow_Effort": (cue("the Undertow throws an arm", 0.7, 60, 2.5), 4, 0.9, -15.0),
    "Undertow_Slap": (cue("arms come down", 0.85, 80, 3), 4, 0.8, -13.0),
    "Undertow_Dunk": (cue("the Undertow holds somebody under", 0.85, 80, 3), 3, 1.9, -14.0),
    "Undertow_Roar": (cue("the Undertow takes one breath", 0.95, 250, 4, 0), 3, 2.9, -12.5),
    "Undertow_Death": (cue("the Undertow lets go", 0.95, 250, 4, 0), 3, 4.4, -13.5),
    "Undertow_Step": (cue("the Undertow puts a hand down", 0.45, 45, 2, 2), 6, 0.35, -18.5),
}


class Mix:
    """Pieces laid over one another in time."""

    def __init__(self, raw, name, number):
        self.raw, self.rng = raw, np.random.default_rng(v.seed(name, number))
        self.takes = json.loads(LIST.read_text(encoding="utf-8"))
        self.people = json.loads(v.LIST.read_text(encoding="utf-8"))
        self.order = {}
        self.number = number
        self.out = np.zeros(RATE * 8)

    def one(self, group):
        """A piece of a group: another in every take, and none twice in one while there are others."""
        pool = self.takes["takes"][group]
        if group not in self.order:
            by_take = np.random.default_rng(v.seed("order", group)).permutation(len(pool))
            self.order[group] = list(np.roll(by_take, -self.number * max(1, len(pool) // 5)))
        q = self.order[group].pop(0)
        self.order[group].append(q)
        return v.read(self.raw, self.takes, pool[q])

    def put(self, x, at, db, slower=1.0, lo=None, hi=None, longest=None, swell=0.0):
        """`db`: how loud its loudest third is against the others'. `slower` makes it deeper and longer."""
        x = stretch(x, slower * self.rng.uniform(0.96, 1.04)) if slower else x.copy()
        if longest and len(x) > longest * RATE:
            x = x[:int(longest * RATE)].copy()
            k = int(len(x) * 0.4)
            x[-k:] *= np.cos(np.linspace(0, np.pi / 2, k)) ** 1.5
        if lo or hi:
            x = band(x, lo or 60, hi)
        if swell:
            k = min(len(x), int(swell * RATE))
            x[:k] *= np.linspace(0, 1, k) ** 2
        h = RATE // 50
        b = np.sqrt(np.mean(np.pad(x, (0, -len(x) % h)).reshape(-1, h) ** 2, axis=1))
        x = x / (np.sort(b)[-max(1, len(b) // 3):].mean() + 1e-9) * 10 ** (db / 20)
        v.place(self.out, x, max(0.0, at), 1.0)
        return at + len(x) / RATE

    def throat(self, sex, kind):
        """A real cry out of the races' list, its pieces cut and turned round so that no word is left."""
        pool = self.people["extra"]["whisper"] if kind == "whisper" else self.people["human"][sex][kind]
        x = v.read(self.raw, self.people, pool[self.rng.integers(len(pool))])
        return x[::-1].copy() if kind == "whisper" else x


def wind_in(x, seconds, power=2.0):
    """A breath taken in: it swells to its end and stops."""
    y = x[::-1].copy()[:int(seconds * RATE)]
    return y * np.linspace(0, 1, len(y)) ** (power / 2)


# ---- The Porch Light: a dead bough with a lamp in it. Timber, a gas flame, glass, and manners.

def porch(m, kind):
    r = m.rng
    if kind == "Idle":  # the flame; a bough leaning; something small going round the glass
        m.put(m.one("gas"), 0.0, -17, 1.25, lo=200, hi=5000, longest=5.0, swell=0.8)
        for k in range(2):
            m.put(m.one("creak"), 0.4 + 2.1 * k + r.uniform(0, 0.7), -3 - 3 * k, r.uniform(1.7, 2.3), hi=3500, longest=2.0, swell=0.25)
        for k in range(4):
            m.put(m.one("glass")[:RATE // 12], r.uniform(0.6, 4.2), -21 + r.uniform(-3, 2), 0.8, lo=1500)
        m.put(m.one("flap"), r.uniform(0.5, 2.0), -14, 0.7, lo=150, longest=1.2)
        m.put(m.one("growl"), 1.0, -13, 2.0, hi=500, longest=3.5, swell=1.2)
    elif kind == "Knock":  # knuckle on its own hollow breastbone
        m.put(m.one("knock"), 0.0, 0, 1.12, longest=0.3)
        m.put(m.one("thud"), 0.0, -8, 0.8, hi=400, longest=0.25)
        m.put(m.one("tap"), 0.004, -14, 1.2, longest=0.08)
    elif kind == "Out":  # a breath drawn in through the flame, and the glass ticking as it cools
        m.put(m.one("out"), 0.0, 0, 0.75, longest=0.45)
        m.put(m.one("flame"), 0.0, -5, 0.85, longest=0.4)
        m.put(m.one("glass"), 0.22, -20, 0.7, lo=2000, longest=0.15)
    elif kind == "Shut":
        for k in range(4):
            m.put(m.one("crack"), 0.02 * k + r.uniform(0, 0.02), -4 * k, 1.35, longest=0.25)
        m.put(m.one("knock"), 0.01, 0, 1.5, longest=0.35)
        m.put(m.one("creak"), 0.08, -9, 1.2, longest=0.6)
        m.put(m.one("glass"), 0.05, -15, 0.9, longest=0.4)
    elif kind == "Hurt":  # green wood splitting, and a voice in it
        m.put(m.one("crack"), 0.0, 0, r.uniform(1.0, 1.4), longest=0.4)
        m.put(m.one("creak"), 0.02, -2, r.uniform(0.62, 0.8), longest=0.55)
        m.put(v.rough(m.one("elk")[:int(0.8 * RATE)], 0.6, r), 0.03, -4, r.uniform(0.85, 1.05), longest=0.5, swell=0.03)
        m.put(m.one("glass"), 0.05, -14, 1.0, longest=0.35)
    elif kind == "Effort":  # the neck lets go
        m.put(m.one("swoosh"), 0.05, -1, r.uniform(1.5, 1.9))
        m.put(m.one("creak"), 0.0, -4, 0.7, longest=0.5)
        m.put(m.one("flame"), 0.02, -5, 0.9, longest=0.45)
        m.put(m.one("growl"), 0.04, -5, 1.5, longest=0.5, hi=1500, swell=0.05)
    elif kind == "Roar":  # it opens: a door nobody has oiled, a stag under it, and the flame let up
        m.put(m.one("groan"), 0.0, -4, 1.6, longest=1.0)
        m.put(m.one("creak"), 0.05, 3, 1.45, longest=1.9, swell=0.25)
        m.put(m.one("creak"), 0.15, -3, 0.85, longest=1.7, swell=0.35)
        e = m.one("elk")
        m.put(v.rough(e, 1.0, r), 0.15, -3, 2.6, longest=2.0, swell=0.3)
        m.put(v.rough(m.one("growl"), 0.6, r), 0.1, 0, 1.4, longest=2.0, swell=0.3)
        m.put(m.one("growl"), 0.2, -3, 1.9, hi=900, longest=1.9, swell=0.3)
        m.put(m.one("flame"), 0.25, -7, 1.5, longest=1.4)
        for k in range(5):
            m.put(m.one("glass"), 0.4 + 0.23 * k, -18, 0.8, longest=0.2)
    elif kind == "Death":  # knees at 0.6 s, trunk at 1.1, the lantern last at 1.5
        m.put(m.one("groan"), 0.0, 0, 1.5, longest=1.3)
        m.put(m.one("elk"), 0.05, -5, 2.0, longest=2.0, swell=0.2)
        m.put(m.one("creak"), 0.2, -3, 1.6, longest=1.3)
        for at, how in ((0.55, -3), (0.68, -5), (1.10, 0)):
            m.put(m.one("crack"), at, how - 2, 1.4, longest=0.4)
            m.put(m.one("thud"), at + 0.03, how, 1.3)
        m.put(m.one("fall"), 1.05, -5, 1.2, longest=1.2)
        m.put(m.one("glass"), 1.48, -2, 1.0)
        m.put(m.one("glass"), 1.55, -7, 0.8)
        m.put(m.one("out"), 1.6, -5, 1.5, longest=1.4)
        m.put(m.one("creak"), 2.6, -15, 2.4, longest=1.3, swell=0.2)
    elif kind == "Step":  # a foot like a bundle of stakes
        m.put(m.one("thud"), 0.0, 0, 0.9, longest=0.25)
        m.put(m.one("knock"), 0.0, -8, 1.5, hi=1500, longest=0.2)
        for k in range(3):
            m.put(m.one("tap"), 0.012 * k + r.uniform(0, 0.01), -12 - 2 * k, 1.4, longest=0.08)


# ---- The Cradle: it hushes, it rocks, it rings. What is in it calls down the line it came by.

def shh(m, at, db, seconds):
    n = int(seconds * RATE)
    x = band(m.rng.normal(size=n), 900, 4200) + 0.5 * band(m.rng.normal(size=n), 300, 1200)
    x *= np.sin(np.linspace(0, np.pi, n)) ** 1.3 * (1 + 0.25 * v.flutter(n, 9, m.rng))
    w = m.throat("", "whisper")
    x = x / np.std(x) + 0.7 * v.fill(w / np.std(w), n) * np.sin(np.linspace(0, np.pi, n)) ** 1.3
    m.put(x, at, db, 1.0)


def cradle(m, kind):
    r = m.rng
    if kind == "Idle":  # rocked back and forth, and hushed at each end of it
        for k in range(3):
            shh(m, 0.1 + 1.55 * k, -3 - k % 2 * 2, 1.15)
            m.put(m.one("creak"), 0.75 + 1.55 * k, -6, 1.5, hi=2500, longest=0.8, swell=0.1)
        m.put(m.one("bones"), r.uniform(0.5, 2.5), -15, 1.3, longest=1.0)
        m.put(m.one("ting"), r.uniform(1.2, 3.4), -8, 1.4, longest=1.4)
        for sex in ("female", "male"):  # someone in there, a long way off
            m.put(v.telephone(m.throat(sex, "Downed"), r), r.uniform(0.3, 2.2), -15, 1.15, longest=2.0, swell=0.3)
    elif kind == "Hurt":
        m.put(m.one("snapbone"), 0.0, -1, 1.2, longest=0.35)
        m.put(m.one("ting"), 0.0, 1, r.uniform(1.0, 1.4), longest=0.9)
        m.put(m.one("bones"), 0.02, -5, 1.0, longest=0.6)
        for k, sex in enumerate(("female", "male", "female")):
            m.put(v.telephone(m.throat(sex, "Hurt"), r, 0.6), 0.02 * k, -3 - 2 * k, (0.95, 1.3, 0.85)[k], longest=0.7)
    elif kind == "Effort":
        m.put(m.one("swoosh"), 0.04, 0, 1.7)
        m.put(m.one("bones"), 0.0, -7, 1.0, longest=0.5)
        shh(m, 0.0, -4, 0.55)
        m.put(m.one("ting"), 0.06, -14, 1.3, longest=0.6)
    elif kind == "Shut":  # nine ribs from the back forward, 28 ms apart, and it is done
        for k in range(9):
            m.put(m.one("snapbone" if k % 3 else "knock"), 0.10 + 0.034 * k, -6 + 0.6 * k, 1.3 - 0.03 * k, longest=0.2)
        m.put(m.one("thud"), 0.36, 0, 1.2, longest=0.35)
        m.put(m.one("bones"), 0.0, -9, 1.2, longest=0.9)
        m.put(v.telephone(m.throat("female" if m.number % 2 else "male", "Fear"), r), 0.38, -9, 1.05, longest=0.7)
    elif kind == "Roar":  # every bell in it, out of step, and all of them who are on the line
        for k in range(4):
            m.put(m.one("ring"), 0.03 + 0.11 * k, 4 - 2 * k, (1.0, 1.35, 0.85, 1.7)[k], hi=9000, longest=1.9 - 0.1 * k, swell=0.02)
        for k in range(4):
            c = v.telephone(m.throat("female" if k % 2 else "male", ("Anger", "Fear", "Pain", "Anger")[k]), r, 0.6)
            m.put(c[::-1].copy() if k == 2 else c, 0.12 + 0.1 * k, -4 - 1.5 * k, (1.25, 0.95, 1.5, 1.1)[k], longest=1.8, swell=0.05)
        m.put(m.one("bones"), 0.1, -7, 1.2, longest=1.8)
        m.put(m.one("growl"), 0.1, -7, 2.0, hi=600, longest=2.0, swell=0.4)
    elif kind == "Death":  # front knees 0.75 s, the rest 1.2, the ribs open from 1.5: and somebody has hung up
        c = m.one("ring")
        n = np.arange(int(min(len(c), RATE * 1.5)))
        slow = np.interp(np.cumsum(np.linspace(1.0, 0.35, len(n))), np.arange(len(c)), c)  # the clapper runs down
        m.put(slow, 0.0, 2, 0, hi=9000)
        shh(m, 0.2, -5, 1.4)
        for at, how in ((0.70, -2), (1.18, 0)):
            m.put(m.one("thud"), at, how, 1.3)
            m.put(m.one("bones"), at, how - 5, 1.2, longest=0.9)
        for k in range(8):
            m.put(m.one("snapbone"), 1.5 + 0.075 * k, -9 - k * 0.6, 1.4, longest=0.2)
        m.put(m.one("creak"), 1.5, -9, 1.8, longest=1.0, swell=0.1)
        m.put(m.one("hangup"), 2.45, -3, 1.0, longest=0.5)
        n = int(1.4 * RATE)
        m.put(v.telephone(v.line_tone(n), r) * np.linspace(1, 0.2, n), 2.95, -17, 0)
    elif kind == "Step":  # the heel of a hand, then its fingers
        m.put(m.one("thud"), 0.0, 0, 0.7, longest=0.15)
        for k in range(4):
            m.put(m.one("tap"), 0.01 + 0.013 * k + r.uniform(0, 0.006), -8 - k, r.uniform(1.0, 1.5), longest=0.06)


# ---- The Undertow: it has just come up for air, every time. Six mouths, no lungs to speak of, and the sea still in it.

def undertow(m, kind):
    r = m.rng
    if kind == "Idle":  # the mouths take turns
        m.put(m.one("surf"), 0.0, -9, 1.3, hi=4000, longest=5.0, swell=1.0)
        m.put(m.one("bubbles"), 0.3, -5, 1.4, hi=2500, longest=4.0, swell=0.4)
        for k in range(6):
            air = m.one("breath" if k % 3 == 1 else "gasp")  # air dragged in past water, and stopped: never a sigh
            m.put(v.rough(wind_in(air, 0.6), 0.9, r), 0.15 + 0.72 * k + r.uniform(-0.12, 0.12), -2 - 4 * r.uniform(), r.uniform(1.4, 2.1), longest=1.0)
        m.put(m.one("cough"), r.uniform(1.0, 3.5), -4, 1.6, longest=0.8)
        for k in range(2):
            m.put(m.one("wet"), r.uniform(0.5, 4.0), -13, 1.2, longest=0.6)
    elif kind == "Hurt":
        m.put(m.one("cough"), 0.02, 0, r.uniform(1.15, 1.45), longest=0.7)
        m.put(m.one("wet"), 0.0, -4, 1.0, longest=0.4)
        m.put(m.one("splash"), 0.0, -9, 1.1, longest=0.5)
        m.put(v.rough(m.one("gasp"), 0.7, r), 0.12, -4, 1.5, longest=0.7)
    elif kind == "Effort":
        m.put(m.one("gasp"), 0.0, 0, 1.25, longest=0.5)
        m.put(m.one("swoosh"), 0.08, -2, 1.9)
        m.put(m.one("splash"), 0.10, -7, 1.0, longest=0.6)
        m.put(m.one("wet"), 0.05, -9, 1.0, longest=0.35)
    elif kind == "Slap":  # nine wet arms, nearly together
        for k in range(6):
            m.put(m.one("thud" if k % 2 else "wet"), 0.014 * k + r.uniform(0, 0.01), -1.5 * k, r.uniform(0.75, 1.1), longest=0.3)
        m.put(m.one("splash"), 0.0, -3, 1.2, longest=0.7)
    elif kind == "Dunk":  # under, up, under, up
        for k in range(3):
            at = 0.62 * k
            m.put(m.one("plunge"), at, 0 - k, 1.05, longest=0.55)
            m.put(m.one("bubbles"), at + 0.08, -4, 0.95, hi=2500, longest=0.5)
            m.put(m.one("cough" if k == 2 else "gasp"), at + 0.36, -5, 0.95, longest=0.35)
        m.put(m.one("lift"), 0.1, -9, 1.1, longest=1.6)
    elif kind == "Roar":  # six breaths in one, held for as long as a wave stands, and out
        for k in range(6):
            m.put(wind_in(m.one("breath" if k % 2 else "gasp"), 0.8), 0.02 * k, -1 - k, r.uniform(1.0, 1.7), longest=0.8)
        m.put(wind_in(m.one("surf")[:RATE], 1.0), 0.0, -5, 0.8, hi=5000)
        for k in range(3):
            c = v.rough(m.throat("female" if k == 1 else "male", "Anger"), 0.9, r)
            m.put(c, 0.62 + 0.05 * k, -2 - 2 * k, (1.7, 1.45, 2.1)[k], hi=3000, longest=1.9)
        m.put(v.rough(m.one("growl"), 0.5, r), 0.6, -2, 1.7, hi=1500, longest=1.9)
        m.put(m.one("wet"), 0.65, -8, 1.8, longest=1.7)
        m.put(m.one("splash"), 0.62, -5, 1.6, longest=1.8)
    elif kind == "Death":  # the breath goes out of it one mouth at a time, and it runs off
        for k in range(5):
            m.put(m.one("breath" if k % 2 else "gasp"), 0.05 + 0.42 * k, -1 - 2.2 * k, 1.5 + 0.12 * k, longest=1.0, swell=0.08)
        m.put(m.one("splash"), 0.68, 0, 1.5, longest=1.3)
        m.put(m.one("thud"), 0.70, -2, 1.3)
        for k in range(9):
            m.put(m.one("thud" if k % 2 else "wet"), 0.92 + 0.07 * ((k * 4) % 9) + r.uniform(0, 0.04), -7 - 0.4 * k, 1.0, longest=0.3)
        m.put(m.one("bubbles"), 1.0, -8, 1.6, hi=1800, longest=2.6, swell=0.2)
        m.put(m.one("lift"), 1.1, -10, 1.3, longest=3.0, swell=0.3)
    elif kind == "Step":  # a wet palm
        m.put(m.one("wet"), 0.0, 0, 0.8, longest=0.2)
        m.put(m.one("thud"), 0.0, -3, 0.75, longest=0.15)
        m.put(m.one("splash"), 0.0, -10, 0.8, longest=0.25)


PEOPLE = ("Downed", "Hurt", "Fear", "Anger", "Pain")  # whose cries are in the Cradle and the Undertow
MAKE = {"PorchLight": porch, "Cradle": cradle, "Undertow": undertow}


def make(raw, name, number):
    _, _, seconds, loud = KINDS[name]
    who, kind = name.split("_")
    m = Mix(raw, name, number)
    MAKE[who](m, kind)
    x = m.out
    e = envelope(x, 20)
    x = x[:min(np.nonzero(e > e.max() * 0.004)[0][-1] + 1, int(seconds * RATE))]
    x = v.settle(x, v.db(envelope(x, 25)[-1] / envelope(x, 25).max()))
    if kind != "Step":
        x = v.room(x, m.rng, wet=0.10 if kind == "Idle" else 0.13)
    x = v.warm(x, 4.0 if who == "Cradle" else -5.0)  # bells and glass are meant to be bright
    return v.finish(x, seconds + 0.2, loud + m.rng.uniform(-1, 0.5))


def faults(name, x):
    """Bells ring thin and bones rattle evenly, so of the voices' faults only the endings count here."""
    return [f for f in v.faults(x) if f.startswith("ends") or (f.startswith("drops") and not name.endswith(("Step", "Knock")))]


def job(args):
    raw, name, number = args
    x = make(raw, name, number)
    v.write(v.SOUNDS / "cues" / name / f"{number + 1}.wav", x)
    return ["%s/%d: %s" % (name, number + 1, f) for f in faults(name, x)]


def write_cues():
    rows = [{"defName": name, **c, "loop": False, "tone": {"wave": "saw", "hz": 90, "seconds": 0.3}} for name, (c, *_) in KINDS.items()]
    CUES.write_text("[\n" + ",\n".join("  " + json.dumps(r, ensure_ascii=False) for r in rows) + "\n]\n", encoding="utf-8")


def write_credits(takes):
    page = v.SOUNDS / "CREDITS.txt"
    before, _, after = page.read_text(encoding="utf-8").partition(HEAD)
    _, _, after = after.partition("\n== ")
    lines = [HEAD, "cues/PorchLight_*/*.wav, cues/Cradle_*/*.wav, cues/Undertow_*/*.wav | cut, slowed and layered from the recordings below (Freesound,",
             "through the FSD50K data set, E. Fonseca et al., https://zenodo.org/records/4060432) and from the people listed with the races' voices"]
    lines += ["%s | %s | %s | %s" % (r["what"], r["author"], r["licence"], r["page"]) for r in takes["recordings"].values()]
    page.write_text(before.rstrip() + "\n\n" + "\n".join(lines) + "\n" + ("\n== " + after if after else ""), encoding="utf-8")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--raw", required=True)
    ap.add_argument("--only", help="monsters or cues by name, comma separated")
    ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args()
    only = a.only.split(",") if a.only else []
    names = [n for n in KINDS if not only or n in only or n.split("_")[0] in only]
    if not names:
        raise SystemExit("no such monster or cue: " + a.only)
    takes, people = [json.loads(p.read_text(encoding="utf-8")) for p in (LIST, v.LIST)]
    v.fetch(Path(a.raw), takes)
    used = {t["from"] for sex in people["human"].values() for kind in PEOPLE for t in sex[kind]} | {t["from"] for t in people["extra"]["whisper"]}
    v.fetch(Path(a.raw), {"recordings": {k: r for k, r in people["recordings"].items() if k in used}})
    for n in names:
        shutil.rmtree(v.SOUNDS / "cues" / n, ignore_errors=True)
    jobs = [(a.raw, n, i) for n in names for i in range(KINDS[n][1])]
    with ProcessPoolExecutor(a.jobs) as pool:
        bad = [line for lines in pool.map(job, jobs) for line in lines]
    write_cues()
    write_credits(takes)
    print("\n".join(["%d files in %d cues, %d faults" % (len(jobs), len(names), len(bad))] + bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
