"""How far the hands are ahead of the body as each attack's blow lands (metres on a 1.80 m man), into
data/defs/Rules/BlowReach.json (docs/design/melee-feet.md "Room for the blow"): python3 tools/melee/hands.py [--write]"""
import sys
from stage import *
from stage import Body2

P = REPO + "/data/defs/Rules/BlowReach.json"; B = Body2("man"); out = {}
for name, c in clips().items():
    if c.get("kind") != "Attack" or c.get("hitSeconds", -1) < 0: continue
    try: q, h = B.at(take(c), c["from"] + c["hitSeconds"])
    except FileNotFoundError: print("no take", name); continue
    X = B.fk(q, h)[1]; out[name] = max(0, round(float(max(X[I["pelvis"]][1] - X[I[f"hand_{d}"]][1] for d in "lr")), 2)); print(f"{name[7:]:26s} {out[name]:.2f}")
if "--write" in sys.argv:
    rows = ",\n".join(f'      "{n}": {v}' for n, v in out.items())
    open(P, "w").write('[\n  {\n    "defName": "BlowReach",\n    "source": "measured from the clips by tools/melee/hands.py --write: metres the hands are ahead of the body as each blow lands, on a 1.80 m man",\n    "clips": {\n' + rows + "\n    }\n  }\n]\n")
