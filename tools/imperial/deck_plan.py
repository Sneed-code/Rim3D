"""The imperial ship's walkable deck: where each room, passage and doorway stands, and what of them is solid.

    python3 deck_plan.py <repo>/data/ships/imperial_deck.json [--look top.png]

One deck, metre cells. PLACES are in the ship's frame here (metres, x to port, y from bow aft, z up); the file is in the map's metres, the
way the game draws it, which is that frame seen in a mirror (x changes sign, as for the whole ship). The game (ShipDeck.cpp) blocks the
cells nothing stands on, lays the solid shapes, hangs the doors and lamps, and posts the guards; Unreal draws the same places.
Solid shapes are measured from the models themselves: every 10 cm square with something between knee and head height.
"""
import argparse
import json
import math
import os
import sys

import bpy  # noqa: I001
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import decks  # noqa: E402
import inside  # noqa: E402
import passages  # noqa: E402
import roomkit  # noqa: E402
from islib import R, T  # noqa: E402

SIZE = 128                                                                              # the map, metres
OX, OY = 118, 21                                                                        # map x = OX - x, map y = y + OY

PLACES = [                                                                              # model, x, y, turned (degrees)
    ("IS_Room_bridge", 48, 35 - (11 + 10.5 * .90), 0), ("IS_Room_armoury", 48, 40, 0), ("IS_Room_engine", 48, 56, 0), ("IS_Room_mess", 34, 40, 0),
    ("IS_Room_quarters", 34, 56, 0), ("IS_Room_quarters", 62, 56, 0), ("IS_Room_hangar", 68.5, 43, 0), ("IS_Cradle", 68.9, 43, 0),
    ("IS_PassTee", 41.5, 37.5, -90), ("IS_PassCorner", 54.5, 37.5, 0), ("IS_PassTee", 41.5, 53.5, 90), ("IS_PassTee", 54.5, 53.5, 90),
    ("IS_PassSide", 41.5, 39, 0), ("IS_PassHangar", 54.5, 39, 0), ("IS_PassFore", 53, 37.5, 90), ("IS_PassAft", 53, 53.5, 90),
    ("IS_PassExt", 40, 37.5, 90), ("IS_PassExt", 40, 53.5, 90), ("IS_PassExt", 68, 53.5, 90),
    ("IS_PassEnd", 28, 37.5, 90), ("IS_PassEnd", 28, 53.5, 90), ("IS_PassEnd", 68, 53.5, -90),
]
DOORS = [(34, 39, 0), (34, 55, 0), (62, 55, 0), (48, 55, 0), (48, 39, 0), (56, 43, -90), (48, 36, 180)]   # doorways: passage side, then the way in
FIGHTER = (68.9, 43, 1.95, 90)
# name, role, floor (x0, y0, x1, y1), steps from the way in, guards at (x, y), loot at (table, x, y)
ROOMS = [
    ("Hangar", "hangar", (57, 35.5, 80, 50.5), 0, [(63.5, 46.5), (66.5, 39.0)], [("SiteArms", 61.4, 47.4)]),
    ("Passages", "passage", (28, 36, 68, 55), 1, [(54.5, 47.5), (41.5, 45.5), (48.5, 53.5)], []),
    ("Mess", "mess", (29.2, 40, 38.8, 51), 2, [(36.5, 48.6)], [("SiteFood", 36.5, 46.5), ("SiteFood", 36.5, 42.5)]),
    ("Armoury", "armoury", (44.3, 40, 51.7, 50), 2, [(49.5, 46.5)], [("SiteArms", 46.5, 45.5), ("SiteArms", 49.5, 41.5)]),
    ("Fore quarters", "quarters", (30.5, 56, 37.5, 67), 2, [], [("SitePersonal", 33.5, 65.5), ("SitePersonal", 35.5, 59.5)]),
    ("Aft quarters", "quarters", (58.5, 56, 65.5, 67), 2, [], [("SitePersonal", 63.5, 65.5), ("SiteMedical", 60.6, 59.5)]),
    ("Engine room", "engine", (39.5, 56, 56.5, 71), 2, [(43.5, 60.5), (53.5, 64.5)], [("SiteParts", 43.5, 66.5)]),
    ("Bridge", "bridge", (36.7, 15.6, 59.3, 35), 3, [(46.5, 30.5), (53.5, 25.5), (45.5, 19.5)], [("SitePapers", 47.5, 29.7)]),
]
ARRIVAL = (75.5, 39.5)                                                                  # in the hangar, by the way out
# eye, what it looks at (ship's frame), field of view: the pictures, and the smoke test `aboard` (printed by --views)
VIEWS = {
    "emblem": ((40.05, 37.30, 1.20), (41.35, 37.48, .0), 58),
    "medallion": ((44.4, 37.85, 1.72), (41.5, 37.45, .42), 74),
    "banner_close": ((54.72, 45.86, 1.42), (55.5, 46.0, 1.36), 58),
    "banner": ((53.55, 46.2, 1.55), (55.5, 46.2, 1.45), 60),
    "hangar": ((77.2, 37.6, 1.7), (60.0, 44.2, 2.2), 74), "hangar_door": ((60.6, 40.6, 1.68), (54.5, 43.4, 1.35), 66),
    "ring": ((54.9, 51.4, 1.68), (54.2, 41.0, 1.4), 70), "crossing": ((44.8, 37.9, 1.68), (40.6, 37.3, 1.35), 74),
    "bridge_door": ((48.4, 39.9, 1.68), (47.9, 30.0, 1.45), 66), "bridge": ((49.8, 33.4, 1.72), (47.4, 20.5, 1.45), 74),
    "armoury": ((49.0, 40.7, 1.68), (47.4, 47.2, 1.25), 74), "mess": ((36.9, 40.8, 1.68), (32.4, 47.6, 1.2), 74),
    "engine": ((42.3, 59.4, 1.7), (49.2, 64.6, 2.9), 78), "engine_door": ((48.7, 53.0, 1.68), (47.8, 62.0, 2.2), 68),
    "quarters": ((34.5, 57.2, 1.68), (33.7, 64.0, 1.15), 74),
}
SQ, TOP, KNEE, HEAD, STEP = .10, 2.75, .32, 1.90, .25


def place(x, y, a, z=0.0):
    return T(x, y, z) @ R(0, 0, a)


def makers():
    return {**{"IS_Room_" + n: f for n, f in {**decks.ROOMS, "hangar": inside.hangar, "bridge": inside.bridge}.items()}, **passages.PIECES}


def pieces():
    """name -> (Kit, its lamps); each is made once."""
    out, make = {}, makers()
    for n in [p[0] for p in PLACES] + ["IS_Doorway", "IS_DoorSill", "IS_DoorLeaf"]:
        if n not in out:
            roomkit.LAMPS.clear()
            k = make[n]()
            out[n] = (k, list(roomkit.LAMPS))
    roomkit.LAMPS.clear()
    return out


def places():
    return [(n, place(x, y, a)) for n, x, y, a in PLACES] + [("IS_Doorway", place(x, y, a)) for x, y, a in DOORS]


def leaves():
    return [place(x, y, a) @ T(s * .5, .5, 0) for x, y, a in DOORS for s in (-1, 1)]


def fill(grid, k, m):
    """Marks the 10 cm squares (and the 25 cm layers) the kit's faces pass through."""
    V = np.array([(m @ p)[:] for p in k.v], np.float64)
    tri = [(f[0], f[i], f[i + 1]) for f in k.f for i in range(1, len(f) - 1)]
    t = V[np.array(tri)]
    t = t[(t[:, :, 2].min(1) < TOP) & (t[:, :, 2].max(1) > KNEE)]
    e = np.sqrt(np.maximum.reduce([((t[:, i] - t[:, (i + 1) % 3]) ** 2).sum(1) for i in range(3)]))
    n = np.maximum(1, np.ceil(e / (SQ * .7))).astype(int)
    for q in np.unique(n):
        s = t[n == q]
        ij = np.array([(i, j) for i in range(q + 1) for j in range(q + 1 - i)], np.float64) / q
        for part in np.array_split(s, max(1, len(s) * len(ij) // 4_000_000 + 1)):
            p = part[:, None, 0] + ij[None, :, :1] * (part[:, None, 1] - part[:, None, 0]) + ij[None, :, 1:] * (part[:, None, 2] - part[:, None, 0])
            p = p.reshape(-1, 3)
            p = p[(p[:, 2] > KNEE) & (p[:, 2] < TOP)]
            ix = np.floor(p / (SQ, SQ, STEP)).astype(int)
            ok = (ix[:, 0] >= 0) & (ix[:, 1] >= 0) & (ix[:, 0] < grid.shape[0]) & (ix[:, 1] < grid.shape[1])
            ix = ix[ok]
            grid[ix[:, 0], ix[:, 1], np.minimum(ix[:, 2], grid.shape[2] - 1)] = True


def heights(got):
    """How high each 10 cm square is filled (0: free), in the ship's frame, up to TOP. What only hangs overhead does not count."""
    n = round(100 / SQ)
    grid = np.zeros((n, n, math.ceil(TOP / STEP)), bool)
    for name, m in places():
        fill(grid, got[name][0], m)
    low = int(HEAD / STEP)
    top = np.zeros((n, n), np.float32)
    body = grid[:, :, :low].any(2)
    for z in range(grid.shape[2]):                                                      # as far up as it goes on without a gap of half a metre
        on = grid[:, :, z] & (body if z < low else top >= (z - 1) * STEP)
        top[on] = (z + 1) * STEP
    top[~body] = 0
    inside_ = np.zeros((n, n), bool)
    for c, f in floors():
        inside_[round(c[0] / SQ):round(c[2] / SQ), round(c[1] / SQ):round(c[3] / SQ)] = True
    # squares one cannot get to from the arrival are inside something: as high as what stands round them
    free = (top == 0) & inside_
    seen = np.zeros_like(free)
    a = (round(ARRIVAL[0] / SQ), round(ARRIVAL[1] / SQ))
    front = [a]
    seen[a] = True
    while front:
        nxt = []
        for x, y in front:
            for u, v in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if 0 <= u < n and 0 <= v < n and free[u, v] and not seen[u, v]:
                    seen[u, v] = True
                    nxt.append((u, v))
        front = nxt
    shut = inside_ & ~seen & (top == 0)
    for x, y in zip(*np.nonzero(shut)):
        if not shut[x, y]:
            continue
        hole, front, rim = [(x, y)], [(x, y)], []
        shut[x, y] = False
        while front:
            nxt = []
            for c, d in front:
                for u, v in ((c + 1, d), (c - 1, d), (c, d + 1), (c, d - 1)):
                    if not (0 <= u < n and 0 <= v < n and inside_[u, v]):
                        rim.append(TOP)                                                 # it lies against the outside
                    elif shut[u, v]:
                        shut[u, v] = False
                        nxt.append((u, v))
                        hole.append((u, v))
                    elif (u, v) not in hole[-1:] and top[u, v] > 0:
                        rim.append(top[u, v])
            front = nxt
        for u, v in hole:
            top[u, v] = max(rim)
    for x, y, u, v in passage_walls():                                                  # ribs and what hangs between them: one straight wall
        x, y, u, v = (round(q / SQ) for q in (x, y, u, v))
        top[x:u, y:v][inside_[x:u, y:v]] = TOP
    return top, inside_


def passage_walls():
    """Strips 40 cm deep along the passages' walls, left open at doorways and crossings."""
    d, out = .4, []
    for x, y, u, v, gaps in ((28, 36, 56, 36 + d, [(47, 49)]), (28, 39 - d, 56, 39, [(33, 35), (40, 43), (47, 49), (53, 56)]), (28, 52, 68, 52 + d, [(40, 43), (53, 56)]),
                             (28, 55 - d, 68, 55, [(33, 35), (47, 49), (61, 63)])):
        at_ = x
        for a, b in [*gaps, (u, u)]:
            out.append((at_, y, a, v))
            at_ = b
    for x, u, gaps in ((40, 40 + d, []), (43 - d, 43, []), (53, 53 + d, []), (56 - d, 56, [(42, 44)])):
        at_ = 39 if u != 56 else 36
        for a, b in [*gaps, (52, 52)]:
            out.append((x, at_, u, a))
            at_ = b
    return out


def floors():
    """The floors one may stand on, x0, y0, x1, y1 in the ship's frame, with what they belong to."""
    out = []
    for n, _, r, *_ in ROOMS:
        if n != "Passages":
            out.append((r, n))
    for x, y, u, v in ((28, 36, 56, 39), (28, 52, 68, 55), (40, 39, 43, 52), (53, 39, 56, 52)):
        out.append(((x, y, u, v), "Passages"))
    for x, y, a in DOORS:
        m = place(x, y, a)
        p, q = m @ Vector((-1, 0, 0)), m @ Vector((1, 1, 0))
        out.append(((round(min(p.x, q.x)), round(min(p.y, q.y)), round(max(p.x, q.x)), round(max(p.y, q.y))), "Doorway"))
    return out


def boxes(top, inside_):
    """The filled squares as few upright boxes: x0, y0, x1, y1, height (ship's frame)."""
    left = np.where(inside_, top, 0).copy()
    out = []
    for x, y in zip(*np.nonzero(left)):
        h = left[x, y]
        if h == 0:
            continue
        u, v = x + 1, y + 1
        while v < left.shape[1] and left[x, v] == h:
            v += 1
        while u < left.shape[0] and (left[u, y:v] == h).all():
            u += 1
        left[x:u, y:v] = 0
        out.append((x * SQ, y * SQ, u * SQ, v * SQ, float(h)))
    return out


def smooth(top):
    """Heights in three steps (one can shoot over the first), so that a bolt does not make a box of its own, and gaps too thin for anybody closed."""
    out = np.zeros_like(top)
    for lo, h in ((.01, 1.0), (1.01, 1.5), (1.51, 3.0)):
        out[top >= lo] = h
    for _ in range(2):
        pad = np.pad(out, 1)
        a, b, c, d = pad[2:, 1:-1], pad[:-2, 1:-1], pad[1:-1, 2:], pad[1:-1, :-2]
        out = np.maximum(out, np.maximum(np.minimum(a, b), np.minimum(c, d)))
    return out


def mirror(m):
    """A place of the ship's frame as twelve numbers in the map's metres, for a model that is itself seen in the mirror (Unreal's import)."""
    F = Matrix.Diagonal((-1, 1, 1, 1))
    w = T(OX, OY, 0) @ F @ m @ F
    return [round(v, 4) + 0.0 for r in w[:3] for v in r]


def way(d):
    return [round(-d[0], 3) + 0.0, round(d[1], 3) + 0.0, round(d[2], 3) + 0.0]


def at(p):
    return [round(OX - p[0], 2), round(p[1] + OY, 2)]


def rect(r):
    return [round(OX - r[2], 2), round(r[1] + OY, 2), round(OX - r[0], 2), round(r[3] + OY, 2)]


def plan(got):
    top, ins = heights(got)
    top = smooth(top)
    solid = boxes(top, ins)
    lamps = []
    for n, m in places():
        for p, sx, sy, d, w, c in got[n][1]:
            q, e = m @ Vector(p), m.to_3x3() @ Vector(d)
            lamps.append(dict(at=[*at(q), round(q.z, 2)], size=[round(sx, 2), round(sy, 2)], way=way(e), watts=round(w, 1), colour=[round(v, 2) for v in c]))
    doors = []
    for m in leaves():
        q = m @ Vector((0, 0, 0))
        doors.append(dict(cell=[math.floor(OX - q.x), math.floor(q.y + OY)], along="y" if abs((m.to_3x3() @ Vector((1, 0, 0))).y) > .5 else "x"))
    rooms = [dict(name=n, role=r, rect=rect(q), depth=d, posts=[at(p) for p in ps], loot=[dict(table=t, at=at((x, y))) for t, x, y in lo]) for n, r, q, d, ps, lo in ROOMS]
    f = place(FIGHTER[0], FIGHTER[1], FIGHTER[3], FIGHTER[2])
    return dict(ship="imperial", size=SIZE, height=3.1, arrival=at(ARRIVAL), floors=[rect(r) for r, _ in floors()], rooms=rooms, doors=doors,
                solids=[[*rect(b[:4]), b[4]] for b in solid], pieces=[dict(model=n, at=mirror(m)) for n, m in places()] + [dict(model="IS_fighter", at=mirror(f))],
                lamps=lamps), top, ins


def write(d, path):
    """One row a line, so that a change can be read in Git."""
    rows = []
    for key, v in d.items():
        if isinstance(v, list) and v and isinstance(v[0], (list, dict)):
            rows.append(f' "{key}": [\n' + ",\n".join("  " + json.dumps(q, separators=(",", ":")) for q in v) + "\n ]")
        else:
            rows.append(f' "{key}": ' + json.dumps(v, separators=(",", ":")))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("{\n" + ",\n".join(rows) + "\n}\n")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("out")
    p.add_argument("--look", default="")
    p.add_argument("--views", action="store_true")
    a = p.parse_args()
    if a.views:                                                                         # rows for SmokeTestAboard.cpp
        f3 = lambda v: "{" + ", ".join(f"{q:.2f}" for q in (OX - v[0], v[1] + OY, v[2])) + "}"  # noqa: E731
        print("\n".join(f'\t\t{{TEXT("{n}"), {f3(e)}, {f3(t)}, {f:.1f}f}},' for n, (e, t, f) in VIEWS.items()))
        return
    bpy.ops.wm.read_factory_settings(use_empty=True)
    d, top, ins = plan(pieces())
    write(d, a.out)
    print({k: len(v) for k, v in d.items() if isinstance(v, list)}, os.path.getsize(a.out) // 1024, "KB")
    if a.look:
        from PIL import Image, ImageDraw
        im = np.zeros((*top.T.shape, 3), np.uint8)
        im[ins.T] = (210, 210, 200)
        for h, c in ((1.0, (90, 150, 200)), (1.5, (210, 160, 60)), (2.0, (190, 90, 60)), (3.0, (60, 60, 70))):
            im[(top.T == h) & ins.T] = c
        pic = Image.fromarray(im).crop((270, 140, 810, 720)).resize((1620, 1740), 0)
        dr = ImageDraw.Draw(pic)
        for x in range(27, 82):
            dr.line([((x - 27) * 30, 0), ((x - 27) * 30, 1740)], fill=(150, 150, 150))
        for y in range(14, 73):
            dr.line([(0, (y - 14) * 30), (1620, (y - 14) * 30)], fill=(150, 150, 150))
        for n, _, _, _, ps, lo in ROOMS:
            for q, c in [(q, (255, 0, 0)) for q in ps] + [((x, y), (0, 0, 255)) for _, x, y in lo]:
                X, Y = (q[0] - 27) * 30, (q[1] - 14) * 30
                dr.ellipse((X - 9, Y - 9, X + 9, Y + 9), fill=c)
        X, Y = (ARRIVAL[0] - 27) * 30, (ARRIVAL[1] - 14) * 30
        dr.ellipse((X - 12, Y - 12, X + 12, Y + 12), fill=(255, 0, 255))
        pic.save(a.look)


if __name__ == "__main__":
    main()
