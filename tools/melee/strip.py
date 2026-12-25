"""A recording of clips played alone at 1x, for looking at them without the sim: python3 strip.py OUT.json weapon clip [clip ...]"""
import json, sys
from stage import clips
T = clips(); rows = []; x = 0.; foe = [90, 0, -1, 0, "", 0, 0, 0, 0, 0, 255, 0]
for n in sys.argv[3:]:
    c = T[n]; r = c["root"]; x0 = x
    for i in range(1, int(c["seconds"] * 30)):
        t = i / 30; f = min(len(r) - 1, i); x = x0 + r[f][0]; rows.append([[x, -r[f][1], 1, 0, n, t, 1, 0, 0, 1 if t < c.get("hitSeconds", 0) else 2, 0, 0], foe])
json.dump(dict(weapons=[sys.argv[2], "none"], shields=[0, 0], foe=0, steps=rows), open(sys.argv[1], "w"))
