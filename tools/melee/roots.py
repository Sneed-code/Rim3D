"""Puts the paths melee_clips.py measured (--root paths.json) into MotionClips.json for the named clips:
python3 tools/melee/roots.py paths.json SpearStep [...]"""
import json, re, sys
P = "data/defs/MotionClips/MotionClips.json"
text = open(P).read(); defs = json.loads(text); paths = json.load(open(sys.argv[1]))
for d in defs:
    name = d["anim"].split("A_")[-1]
    if name not in sys.argv[2:]: continue
    path = paths[name]; a = round(d["from"] * 30); b = round((d["from"] + d["seconds"]) * 30); base = path[min(a, len(path) - 1)]
    root = [[round(p[0] - base[0], 4), round(p[1] - base[1], 4), 0] for p in (path[min(i, len(path) - 1)] for i in range(a, b + 1))]
    assert len(root) == len(d["root"]), (d["defName"], len(root), len(d["root"]))
    at = text.index(f'"defName": "{d["defName"]}"'); lo = text.index('"root":', at); depth = 0; k = text.index("[", lo); hi = k
    while True:
        depth += {"[": 1, "]": -1}.get(text[hi], 0); hi += 1
        if depth == 0: break
    text = text[:k] + json.dumps(root) + text[hi:]; print(d["defName"], root[-1])
json.loads(text); open(P, "w").write(text)
