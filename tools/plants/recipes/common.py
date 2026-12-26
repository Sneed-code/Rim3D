"""
What every recipe file shares. A recipe is a function recipe(b, r, age): b a kit.Builder, r a seeded random.Random.
Ages: young, grown, old, dying, dead. Everything is in metres at natural size; the game scales to the height it wants.
Direct photo-scanned plants (ferns, gingers, small palms, grasses, water lilies) need no recipe: see build.py's SCANS.
"""
import numpy as np

from kit import polar

GOLD = 2.39996
RECIPES = {}


def recipe(name, ages, variants=2, attach="Ground"):
    def wrap(fn):
        RECIPES[name] = dict(fn=fn, ages=ages.split(), variants=variants, attach=attach)
        return fn
    return wrap


def rosette(b, r, foot, n, pieces, L, petiole, el, droop=0.7, fold=0.15, dry=(), dry_share=0.0, tint="", dry_tint="", rows=8, pet_r=0.012,
            sag=0.5, size_new=0.55, width=1.0, wave=0.03, turn=None, always=True):
    """Leaves on stalks round one growing point: outer ones older, lower and larger. el = (outermost, newest) elevation."""
    turn = r.uniform(0, 6.28) if turn is None else turn
    for i in range(n):
        f = i / max(1, n - 1)
        e = el[0] + (el[1] - el[0]) * f + r.uniform(-0.12, 0.12)
        old = bool(dry) and f < dry_share
        p = r.choice(dry if old else pieces)
        s = (1 - (1 - size_new) * f) * r.uniform(0.82, 1.1)
        b.leaf(*p, np.asarray(foot, float) + polar(turn + i * GOLD, 0) * 0.02, polar(turn + i * GOLD, e if not old else e * 0.3), L * s,
               droop=droop * r.uniform(0.7, 1.3) * (1.8 if old else 1), fold=fold * (2.5 if old else 1), petiole=petiole * s * r.uniform(0.85, 1.15),
               pet_r=pet_r * (0.6 + 0.5 * s), roll=r.uniform(-0.3, 0.3), rows=rows, tint=dry_tint if old else tint, sag=sag, width=width, wave=wave, always=always)
