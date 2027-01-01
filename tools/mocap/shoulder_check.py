"""Do the shoulders hang right in every recorded move? (sneed 2027-01-01: "literally all the clips ... seemed to have the same issue".)

    PAIR_WORK=... blender -b -P tools/mocap/pair/extract.py -- CLIP ...     # once per clip
    PAIR_WORK=... python3 tools/mocap/shoulder_check.py [CLIP ...] [--table]  # no names: every clip extracted

Each clip on eight bodies, small to huge, as the game puts it there. Looked at wherever an arm hangs (under 45 degrees from straight down the chest):
how far the collarbone stands from its place in the body's own rest pose. First as recorded, then after the game's rule (ShoulderHang.cpp,
tools/melee/shoulders.py). --write keeps the answers in assets/shoulders_checked.json, where tools/check_defs.py (so every online run) wants to find
every clip of assets/animations.json: a new clip, or a change of the rule, fails until this has been run over it. FAILS when after the rule a shoulder is more than 12 degrees too high or too low for over one in twenty of those frames."""
import os, sys
sys.path[:0] = [os.path.join(os.path.dirname(os.path.abspath(__file__)), *p) for p in (("pair",), ("..", "melee"))]
from multiprocessing import Pool
import numpy as np
from paths import WORK
from cast import who
from pose import Clip, Retarget, I
import json
import shoulders as sh
from paths import REPO

CAST = ["man", "woman", "smallwoman", "bigman", "bigwoman", "giant", "giantobese", "obesewoman"]
DOWN, SIDE = 45., .05      # an arm this near to hanging is looked at; so many of its frames may be over
HIGH, LOW = 12., -12.      # degrees from rest: what is called too high, too low
FELT = 30                  # frames an arm must hang in a clip to be worth a word
GROUPS = (("executions", ("Exec", "SpearFinish")), ("two people", ("Pair", "BackRub", "PassDrink")), ("smoking, drinking, drugs", ("Smoke", "LightUp", "Drink", "Snort", "Inject", "TakePill", "Tea")),
          ("fighting, spells", ("Cast", "Dash", "Leap", "Flurry", "Whirl", "Storm", "Throw", "Bag", "Lich", "Flayer", "Troll", "Skeleton", "Blast", "Shield", "Hunt", "Load", "Flinch", "Push", "Force", "Whip", "Cane", "Terrified", "Cower", "Choke", "Scream", "Parry", "Kick", "GreatSword", "Pro", "Axe", "Blade", "Boxing", "Club", "Cross", "Dizzy", "Dual", "Fencing", "Guard", "Hammer", "Heavy", "Hit", "Hook", "Katana", "Kendo", "Knife", "Lead", "Low", "Lunge", "OneHand", "Sword", "Spear", "Staff", "Stumble", "GettingUp", "TwoHand", "Mace", "Uppercut", "Shadow", "Stab", "Punch")),
          ("carrying, lifting", ("Carry", "Haul", "Drag", "Lift", "Heave", "Shoulder", "PickUp", "HandOver", "Clear")),
          ("riding, vehicles, swimming", ("Ride", "Mount", "Dismount", "Enter", "Exit", "Drive", "Fly", "Swim", "Pool", "Float", "Row", "StandingRow", "Call", "Marshal", "MechClimb", "FallFrom")))
def group(n): return next((g for g, k in GROUPS if any(n.startswith(x) if x != "Carry" else "Carry" in n for x in k)), "work and everyday")


def one(a):
    n, k = a; b = who(k); r = Retarget(b, Clip(n)); H = b["head"]; out = []
    for f in np.arange(0, max(1, r.c.L - 1), 3):
        D, X = r.at(f, hang=False); E = sh.ease(H, D, X)
        for s in "lr":
            c, u, e = (I[x + s] for x in ("clavicle_", "upperarm_", "lowerarm_")); up = D[I["spine_03"]]; arm = sh.up(up, X[e] - X[u]) + 90
            if arm < DOWN: out.append([sh.raised(H, *q)["lr".index(s)][0] for q in ((D, X), E)])
    return n, k, np.array(out).reshape(-1, 2)


def rule(): return {"free": sh.FREE, "full": sh.FULL, "low": sh.LOW, "high": sh.HIGH, "sunk": sh.DOWN, "soft": sh.SOFT, "kept": sh.KEPT}


def kind(v): return "-" if len(v) < FELT / 3 else "HIGH" if (v > HIGH).mean() > SIDE else "LOW" if (v < LOW).mean() > SIDE else "fine"


if __name__ == "__main__":
    names = [x for x in sys.argv[1:] if x[0] != "-"] or sorted(x[:-4] for x in os.listdir(WORK + "/clips") if x.endswith(".npz"))
    for k in CAST: who(k)
    with Pool(4) as p: R = p.map(one, [(n, k) for n in names for k in CAST], chunksize=7)
    bad, tab = [], {}
    for n in names:
        V = {k: v for m, k, v in R if m == n}; 
        for w in ("man", "woman"): t = tab.setdefault((group(n), w), dict.fromkeys(("HIGH", "LOW", "fine", "-"), 0)); t[kind(V[w][:, 0])] += 1
        for k, v in V.items():
            if kind(v[:, 1]) in ("HIGH", "LOW"): bad.append((n, k, kind(v[:, 1]), v[:, 1]))
        for w in ("man", "woman") if "--table" in sys.argv else ():
            v = V[w]
            if len(v): print(f"{n:24}{w:7}{kind(v[:, 0]):5} as recorded {v[:, 0].mean():6.1f} ({np.percentile(v[:, 0], 5):6.1f} to {np.percentile(v[:, 0], 95):6.1f})   in the game {v[:, 1].mean():6.1f} ({v[:, 1].min():6.1f} to {v[:, 1].max():6.1f})")
    print(f"{'as recorded':32}{'on a':7}{'too high':>9}{'too low':>9}{'fine':>6}{'arms never hang':>17}")
    for (g, w), t in sorted(tab.items()): print(f"{g:32}{w:7}{t['HIGH']:9}{t['LOW']:9}{t['fine']:6}{t['-']:17}")
    for n, k, w, v in bad: print(f"FAIL {n} on {k}: shoulder too {w.lower()}, {v.min():.0f} to {v.max():.0f} degrees from rest")
    if "--write" in sys.argv:
        p = REPO + "/assets/shoulders_checked.json"; L = json.load(open(p)) if os.path.exists(p) else {}; L.setdefault("onlyOnPc", []); C = L.setdefault("clips", {}); L["rule"] = rule()
        for n in names:
            V = {k: v for m, k, v in R if m == n}; C[n] = {"passed": not any(b[0] == n for b in bad), **{w: [kind(V[w][:, 0]), *(round(float(V[w][:, i].mean()), 1) for i in (0, 1))] if len(V[w]) else ["-"] for w in ("man", "woman")}}
        L["onlyOnPc"] = [n for n in L["onlyOnPc"] if n not in C]
        open(p, "w").write("{\n" + ",\n".join(f'"{k}": ' + (json.dumps(v) if k != "clips" else "{\n" + ",\n".join(f'  "{n}": {json.dumps(v[n])}' for n in sorted(v)) + "\n}") for k, v in sorted(L.items(), key=lambda q: q[0] == "clips")) + "\n}\n")
    print("shoulders:", "FAILED" if bad else "passed", len(names), "clips on", len(CAST), "bodies"); sys.exit(bool(bad))
