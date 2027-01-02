"""Finds which hand rests where in every motion for two and writes `touches` and `closer` into data/defs/Motions/Motions.json
(docs/design/pair-motions.md). One rule for all of them (colony::pairfit::findTouches); nothing is set by hand.

    tools/mocap/pair/setup.sh                                          once
    blender -b -P tools/mocap/pair/extract.py -- PairHugA PairHugB     each clip a motion names
    python3 tools/mocap/pair/find_touches.py [--check] [motions]

A motion for two is one with a `partner` clip, or (its patient lies there without a motion of its own) one whose clip has a
<clip>Partner beside it. The clips' two are put on one 1.80 m body, as the camera saw them.
"""
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from paths import REPO, WORK
from rule import BB, L, SPOTS, Retarget, clip, pair, who

DEFS = REPO + "/data/defs/Motions/Motions.json"
TAKES = REPO + "/data/defs/MotionTakes/MotionTakes.json"
FPS = 30.0
PASSING = 0.35  # seconds before and after a thing changes hands in which the hands stay together (ours)


def found(motion):
    man = who("man")
    name = motion["clip"]
    other = motion.get("partner")
    loop = motion["defName"] in LOOPS
    if other:
        frames = min(clip(name).L, clip(other).L)
        frames = min(frames, int(motion.get("to", 99) * FPS))
        rate = motion.get("rate", 1)
        two = [pair(motion["defName"], man, man, f / FPS / rate, seat=0.42 if motion.get("anchor") == "seat" else None) for f in range(frames)]
    else:
        lead, partner = Retarget(man, clip(name)), Retarget(man, clip(name + "Partner"))
        frames = min(lead.c.L, partner.c.L)
        two = [((man, *lead.at(f)), (man, *partner.at(f))) for f in range(frames)]
    out = np.zeros(180)
    n = L.pf_find(np.array([BB(*t[0]) for t in two]), np.array([BB(*t[1]) for t in two]), frames, FPS, loop, out)
    side = ("left", "right")
    rows = [{"by": ("lead", "partner")[int(t[0])], "hand": side[int(t[1])], "on": SPOTS[int(t[2])], "side": side[int(t[3])],
             "from": round(float(t[4]), 2), "to": round(float(t[5]), 2), **({"slides": True} if t[6] else {})} for t in out[:7 * n].reshape(-1, 7)]
    # What changes hands (`passes`): the tracking keeps the two hands a little apart, and the finder sees nothing. The giver's hand goes to the other's.
    # Nor do two who share something hold hands otherwise.
    if motion.get("passes"):
        rows = [r for r in rows if r["on"] != "Hand" or any(r["from"] - PASSING <= at <= r["to"] + PASSING for at in motion["passes"])]
    for k, at in enumerate(motion.get("passes", [])):
        by = k % 2
        if not any(r["from"] <= at <= r["to"] and r["on"] == "Hand" for r in rows):
            rows.append({"by": ("lead", "partner")[by], "hand": "right", "on": "Hand", "side": "right", "from": round(at - PASSING, 2), "to": round(at + PASSING, 2)})
    return rows, round(float(out[179]), 3) if other else 0.0


def line_with(line, rows, closer):
    line = re.sub(r', "closer": [-0-9.]+', "", re.sub(r', "touches": \[.*?\]', "", line))
    more = (f', "closer": {closer}' if closer else "") + (f', "touches": {json.dumps(rows)}' if rows else "")
    at = line.rindex("}")
    return line[:at] + more + line[at:]


if __name__ == "__main__":
    takes = json.load(open(TAKES)) if os.path.exists(TAKES) else []
    LOOPS = {m["defName"] for m in json.load(open(DEFS)) if any(t["defName"] == m.get("clip") and t.get("loop") for t in takes)}
    text = open(DEFS).read()
    lines = text.split("\n")
    only = [a for a in sys.argv[1:] if a[0] != "-"]
    for i, line in enumerate(lines):
        if '"clip"' not in line or (only and not any(f'"defName": "{n}"' in line for n in only)):
            continue
        motion = json.loads(line.strip().rstrip(","))
        if any(t["defName"] == motion["clip"] and t["seconds"] == 0 for t in takes):
            continue  # still to be filmed
        if not motion.get("partner") and not os.path.exists(f"{WORK}/clips/{motion['clip']}Partner.npz"):
            continue
        rows, closer = found(motion)
        given = [t for t in motion.get("touches", []) if t.get("given")]  # a thing that goes from hand to hand: theirs meet then, whatever the film had
        rows = given + [r for r in rows if not any(r["by"] == t["by"] and r["hand"] == t["hand"] and r["from"] < t["to"] and r["to"] > t["from"] for t in given)]
        closer = closer if len(rows) > len(given) else 0.0  # all given: the distance is, too, and the arm reaches the rest
        lines[i] = line_with(line, rows, closer)
        print(motion["defName"], "closer", closer, *(f"{r['by']} {r['hand']} on {r['side']} {r['on']} {r['from']}-{r['to']}" for r in rows), sep="\n  ")
    new = "\n".join(lines)
    json.loads(new)
    if "--check" in sys.argv:
        sys.exit(new != text)
    open(DEFS, "w").write(new)
