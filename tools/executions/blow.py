"""The blow of an execution, measured from the very clip the game plays: where the blade comes down, for a neck at any height, so that the
killer stands where the recorded blow lands by itself (Executions.h, ExecutionBlow). Metres and seconds of a 1.80 m man, from where the
clip begins and the way it faces then: ahead, right. python3 tools/executions/blow.py [--write] measures every move of ExecutionMoves.json."""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "../melee"))
from stage import *
from stage import Body2, clips as stage_clips

def clips(rows=stage_clips()):
    """The game's clips, and those the tools alone still use to lay out a scene (preview_clips.json)."""
    return rows | {d["defName"]: d for d in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "preview_clips.json")))}


MOVES = REPO + "/data/defs/Rules/ExecutionMoves.json"
HEIGHTS = (.12, .20, .30, .40, .50, .60)  # of the middle of the neck


def played(who, name, weapon, before=.5, after=.9, face=(1., 0.), at=(0., 0.), feet=True, end=None, linger=0., creep=.1, come=None):
    """The body's frames (stage.py's `out`) for one blow out of the stance and back into it, FPS a second; and how many come before it.
    `come`: where it is before that, walking up (metres from where the clip begins, by seconds before 0).
    With `end` the clip is cut there and creeps on for `linger` seconds, as Executions.cpp plays it."""
    T = clips(); c = T[name]; b = Body2(who) if isinstance(who, str) else who; f = Fighter(b, weapon, T, feet); k = b.k / Body2("man").k
    r = c["root"]; rows = []
    way = np.array(face); side = np.array([-way[1], way[0]])  # the sim's right: x east, y south
    for i in range(int((before + c["seconds"] + after) * 30) + 1):
        t = i / 30 - before; on = 0 < t < c["seconds"]
        if end: on = 0 < t < end + linger; t = t if t <= end else end + creep * (min(t, end + linger) - end)
        q = r[int(np.clip(round(t * 30), 0, len(r) - 1))]
        p = np.array(at) + (way * q[0] + side * q[1]) * k + (np.array(come(t)) if come and t < 0 else 0); rows.append([*p, *way, name if on else "", t if on else 0., 1., 0, 0, 0, 0, 0])
    for i in range(1, len(rows)):
        for a in range(FPS // 30): f.frame(rows[i], rows[i - 1], (a + 1) / (FPS // 30), 1 / FPS)
    return f.out, int(before * FPS)


def blade(o, s):
    p, w = grip(o["X"]); return p + w * s, w


def measure(name, weapon, reach):
    """(height, seconds, ahead, right, the blade's way: ahead, right) as the blade comes down on a neck at each height. It is cut `reach` from the
    grip; where the blow doesn't get that low, as near to it as does, and up to 3 cm over the middle of the neck."""
    out, n = played("man", name, weapon); T = clips()[name]; rows = []; fr = range(n + 6, n + int(T["seconds"] * FPS)); low = lambda r: min(blade(out[i], r)[0][2] for i in fr)
    for z in HEIGHTS:
        best = None; r = next((r for r in np.arange(reach, 1.03, .02) if low(r) <= z + .03), None)
        for i in fr if r else ():
            h = max(z, low(r) + .004); a, b = blade(out[i - 1], r)[0], blade(out[i], r)[0]
            if a[2] > h >= b[2]: u = (a[2] - h) / (a[2] - b[2]); p = a + (b - a) * u; w = blade(out[i], r)[1]; best = ((i - 1 + u - n) / FPS + 1 / FPS, p[0], -p[1], w[0], -w[1])
        rows.append((z, best))
    return rows


def written(m):
    """A move of ExecutionMoves.json with what was measured filled in: landings, room."""
    rows = [(z, r) for z, r in measure(m["clip"], m["weapon"], m["reach"]) if r]; out, n = played("man", m["clip"], m["weapon"]); room, sweep = set(), set()
    for i, o in enumerate(out[n:n + int(m["end"] * FPS)]):
        for s in (.3, .6, .9, m["length"]):
            p = blade(o, s)[0]
            q = (round(p[0] * 5) / 5, round(-p[1] * 5) / 5)
            if p[2] < 2.2: sweep.add(q)
            if p[2] < 1.6 and i > .6 * FPS: room.add(q)
    m["landings"] = [round(float(x), 3) for z, r in rows for x in (z, r[0], r[1], r[2])]; m["room"], m["sweep"] = ([round(x, 1) for q in sorted(s) for x in q] for s in (room, sweep))


def stabs(m, skin=.20, low=.12):
    """The same for a shaft driven down through a back (`"aim": "Ribs"`): where its point comes down on one lying there, `length` below the upper fist."""
    from spear import palm, shaft
    out, n = played("man", m["clip"], m["weapon"], end=m["end"]); T = clips()[m["clip"]]; hit = n + int(T["hitSeconds"] * FPS); point = lambda o, s: palm(o["X"], "r") + shaft(o["X"]) * s
    i = next(i for i in range(hit - FPS // 6, len(out)) if point(out[i], m["length"])[2] < skin + .01); p = point(out[i], m["length"]); w = shaft(out[i]["X"]); room = set()
    for o in out[n:n + int(m["end"] * FPS)]:
        for s in np.linspace(-.45, m["length"], 7):
            q = point(o, s)
            if low < q[2] < 2.2: room.add((round(q[0] * 5) / 5, round(-q[1] * 5) / 5))
    m["landings"] = [round(float(x), 3) for x in (skin, (i - n) / FPS, p[0], -p[1])]; m["room"] = m["sweep"] = [round(x, 1) for q in sorted(room) for x in q]
    print("%s: at %.3f s, %.2f ahead, %.2f right, shaft %.0f degrees down" % (m["clip"], *m["landings"][1:], np.degrees(np.arcsin(-w[2]))))


if __name__ == "__main__":
    d = json.load(open(MOVES))
    for m in d[0]["moves"]:
        if m.get("aim") == "Ribs": stabs(m); continue
        for z, r in measure(m["clip"], m["weapon"], m["reach"]): print("%s, neck at %.2f:" % (m["clip"], z), "never" if r is None else "at %.3f s, %.2f ahead, %.2f right, blade %.0f degrees" % (*r[:3], np.degrees(np.arctan2(r[4], r[3]))))
        if "--write" in sys.argv: written(m)
    if "--write" in sys.argv: open(MOVES, "w").write("[\n " + json.dumps(d[0]) + "\n]\n")
