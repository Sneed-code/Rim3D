"""Room for the blow (docs/design/melee-feet.md), measured on a 1.80 m man into data/defs/Rules/BlowReach.json.
clips: how far the body is ahead of its middle as the blow lands: its hands as
they carry through it, or a foot or knee stepped out further, with room for the other one's own front foot.
after: how far ahead the weapon still lies from 0.3 s after the blow, in the lane where the other one stands.
python3 tools/melee/hands.py [--write]"""
import sys
from stage import *
from stage import Body2

P = REPO + "/data/defs/Rules/BlowReach.json"; B = Body2("man"); near = {}; after = {}
LANE, TALL, LIMB = .35, 1.9, .25


def blade(name): return next((m for k, m in (("Unarmed", 0), ("Spear", 0), ("Riposte", 0), ("Hammer", .86), ("TwoHand", 1.1)) if k in name), .72)


for name, c in clips().items():
    if c.get("kind") != "Attack" or c.get("hitSeconds", -1) < 0: continue
    hit = c["hitSeconds"]; hands = legs = tip = 0.
    try:
        for t in np.arange(0, c["seconds"], 1 / 30):
            q, h = B.at(take(c), c["from"] + t); X = B.fk(q, h)[1]; mid = X[I["pelvis"]]; ahead = lambda *n: max(mid[1] - X[I[f"{b}_{d}"]][1] for b in n for d in "lr")
            if -1 / 60 <= t - hit <= .12: hands = max(hands, ahead("hand"))
            if -.15 <= t - hit <= .12: legs = max(legs, ahead("ball", "calf") + LIMB)
            if t - hit >= .3 and blade(name):
                p, way = grip(X)
                for s in np.linspace(0, blade(name), 8):
                    e = p + way * s
                    if abs(e[0] - mid[0]) < LANE and e[2] < TALL: tip = max(tip, mid[1] - e[1])
    except FileNotFoundError: print("no take", name); continue
    near[name] = round(float(max(hands, legs)), 2)
    if tip > near[name]: after[name] = round(float(tip), 2)
    print(f"{name[7:]:26s} hands {hands:.2f} legs {legs:.2f} after {tip:.2f}")
if "--write" in sys.argv:
    rows = lambda d: ",\n".join(f'      "{n}": {v}' for n, v in d.items())
    open(P, "w").write('[\n  {\n    "defName": "BlowReach",\n    "source": "measured from the clips by tools/melee/hands.py --write, metres on a 1.80 m man. clips: how far the hands (or a foot or knee stepped out further) are ahead of the body as each blow lands; after: how far ahead the weapon still lies while the body gets up out of the blow",\n    "clips": {\n' + rows(near) + '\n    },\n    "after": {\n' + rows(after) + "\n    }\n  }\n]\n")
