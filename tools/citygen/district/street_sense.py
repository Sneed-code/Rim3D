#!/usr/bin/env python3
"""Does a district make sense to somebody walking through it? Counts, from the finished placement alone (Tools/district --out):
houses that look like the one beside them, damage and signs that repeat, things in windows, in each other or in the air, doors that are
blocked or that no path leads to, and how much is worn. It knows nothing of the rules that built the place, so it can judge them.

  python3 tools/citygen/district/street_sense.py out/*.json [--json numbers.json] [--worst 5]
One process a file; the biggest district takes about half a minute. Needs numpy and scipy."""
import argparse
import collections
import concurrent.futures
import json
import math
import os
import re
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
FACE = re.compile(r"^(DX_(Window[AB]3|DoorWall3|Loggia[AB]3|Louvre3|Wall3|Sheet3)|SR_(Window|Wall)_|ST_Face|CC_Face|PA_Face|HG_Face|FU_Face|DC_Face)")
GROUND_BAY = re.compile(r"^(DX_(Shop|Shutter|Entry)|ST_Under|CC_Arcade|PA_Under|DC_Under|FU_Face|HG_Face)")
ON_WALL = re.compile(r"^(SR_AC_|RD_AC_Unit|exterior_aircon|DX_WallVent|DX_TiePlate|DX_BrickPatch|DX_Conduit3|DX_PipeV|DX_PipeBig|SR_Downpipe|SR_MeterBank|DX_Hood3|DX_WindowS|DX_BladeSign|RD_Payphone)")
OVER_GLASS = re.compile(r"^(SR_AC_|RD_AC_Unit|exterior_aircon|DX_WallVent|DX_TiePlate|DX_BrickPatch|DX_Conduit3|DX_PipeV|DX_PipeBig|SR_Downpipe|SR_MeterBank|DX_BladeSign|RD_Payphone)")
ON_ROOF = re.compile(r"^(DX_Shack|SR_RoofHut|SR_WaterTank|UR_Tank|SR_Aerial|ST_Roof|CC_Machines|CC_Mast|plastic_monobloc)")
# On the ground, but part of the ground, of a building, of a road, or growing in something.
NO_THING = re.compile(r"^(SM_|RM_|NC_(Wall|Glass|Corp|Mega|Edge|Bridge|Roof|Deck(Slab|Edge|Column)|Sign)|DX_(Pavement|Shell|Roof|Drain|Lot|Planter|Moss|Parapet|Column|Beam|Strip|Pipe|LightTrail|Tower|Far|Win|Wall|Door|Shop|Shut|Entry|Bulb|Paper|Basket|Vine|Tarp|Cloth|Fish|Produce|Steam|Vent)|AV_(Gutter|Crossing|LaneMark|Stop|Zebra|Arrow)|"
                      r"CC_(Far|Arcade|Face|Post|Edge|Tree|Grate)|ST_(Under|Face|Edge)|PA_(Under|Face|Edge|Parterre|Basin)|HG_(Face|Edge|Lawn|Wall|Hedge|Gate|Pool|Pergola)|DC_(Walk|Under|Face|Edge|Gang|SeaWall|Stilt)|FU_(Face|Edge|Fence|Rack|Saw)|"
                      r"GB_(Grass|Paddy|Fence|Beds|House|Barn)|HW_|CT_|TC_|TR_|VN_|IS_|G_|BR_|UR_Weed|UR_Palm|UR_Plant|SR_Downpipe|SR_MeterBank|water_manhole|RD_(Litter|Road|Sign_Lane|Manhole|Tree_Guard|Barrier|Drain|Grate|Speed|Puddle|Patch|Works|Payphone|Paint))")
ON_BARE = re.compile(r"^(DX_(Win|Door|Loggia|Louvre|Infill|Shop|Shut|Entry|Pipe|WallVent|Conduit|BrickPatch)|SR_(Window|AC_|Downpipe|CableRun|MeterBank)|RD_AC|exterior_aircon|[A-Z]{2}_(Face|Under|Arcade))")
BARE = 5      # metres: a square of wall this big with nothing on it
WORN_PIECE = re.compile(r"^DX_BrickPatch")


def turn(yaw):
    r = np.radians(yaw)
    return np.cos(r), np.sin(r)


class Things:
    """A bunch of placed boxes: middle, half sizes, way they face, foot and top."""
    def __init__(self, rows, boxes, names, ids):
        rows, boxes = np.asarray(rows, float).reshape(-1, 14), np.asarray(boxes, float).reshape(-1, 6)
        self.row, self.name, self.ids = rows, names, ids
        c, s = turn(rows[:, 3])
        x0, x1 = boxes[:, 0] * rows[:, 6], boxes[:, 3] * rows[:, 6]
        y0, y1 = boxes[:, 1] * rows[:, 7], boxes[:, 4] * rows[:, 7]
        mx, my = (x0 + x1) / 2, (y0 + y1) / 2
        self.c, self.s = c, s
        self.x, self.y = rows[:, 0] + c * mx - s * my, rows[:, 1] + s * mx + c * my
        self.hx, self.hy = np.abs(x1 - x0) / 2, np.abs(y1 - y0) / 2
        self.z0, self.z1 = rows[:, 2] + boxes[:, 2] * rows[:, 8], rows[:, 2] + boxes[:, 5] * rows[:, 8]

    def __len__(self):
        return len(self.x)


def pairs(a, b, reach, same=False):
    """Index pairs of things whose middles are within `reach` of each other."""
    from scipy.spatial import cKDTree
    if not len(a) or not len(b):
        return np.zeros((0, 2), int)
    if same:
        return cKDTree(np.c_[a.x, a.y]).query_pairs(reach, output_type="ndarray")
    out = cKDTree(np.c_[a.x, a.y]).sparse_distance_matrix(cKDTree(np.c_[b.x, b.y]), reach, output_type="coo_matrix")
    return np.c_[out.row, out.col]


def hit(a, b, p, slack=.05):
    """Which of these pairs of boxes really stand in one another, by more than `slack` metres every way."""
    if not len(p):
        return np.zeros(0, bool)
    i, j = p[:, 0], p[:, 1]
    ok = np.minimum(a.z1[i], b.z1[j]) - np.maximum(a.z0[i], b.z0[j]) > slack
    dx, dy = b.x[j] - a.x[i], b.y[j] - a.y[i]
    cc, ss = np.abs(a.c[i] * b.c[j] + a.s[i] * b.s[j]), np.abs(a.c[i] * b.s[j] - a.s[i] * b.c[j])
    for ux, uy, r in ((a.c[i], a.s[i], a.hx[i] + b.hx[j] * cc + b.hy[j] * ss), (-a.s[i], a.c[i], a.hy[i] + b.hx[j] * ss + b.hy[j] * cc),
                      (b.c[j], b.s[j], b.hx[j] + a.hx[i] * cc + a.hy[i] * ss), (-b.s[j], b.c[j], b.hy[j] + a.hx[i] * ss + a.hy[i] * cc)):
        ok &= r - np.abs(dx * ux + dy * uy) > slack
    return ok


def judge(path):
    d = json.load(open(path))
    book = json.load(open(os.path.join(ROOT, "data/city/district_pieces.json")))["pieces"]
    rules = json.load(open(os.path.join(ROOT, "data/city/districts.json")))
    openings = rules["sense"]["glass"]
    for base, box in rules["sense"]["boxes"].items():
        book.setdefault(base, {"box": box})
    foot = {}  # what of a piece is lower than a man's head: a lamp's post, not the arm over the road
    for base, one in book.items():
        low = [h for h in one.get("solid", []) if min(h[2::3]) < 2.0]
        foot[base] = [min(min(h[k::3]) for h in low) for k in range(3)] + [max(max(h[k::3]) for h in low) for k in range(3)] if low else one["box"]
    doors = {}
    for f in rules["rooms"]["fronts"].values():
        for base in f["of"] + [f["open"]]:
            if not f.get("whole") and base != "FU_FaceBrick0":  # a wall with a window in it, until it is opened
                doors[base] = (f["doorX"], f["halfDoor"])
    n = {"district": os.path.basename(path)[:-5]}

    # ---- the houses
    houses = []
    for l in d.get("lots", []):
        if l["kind"] == 3 or l["building"]:
            continue
        c, s = turn(l["yaw"])
        houses.append((l["x"] + c * l["w"] / 2 - s * l["d"] / 2, l["y"] + s * l["w"] / 2 + c * l["d"] / 2, l["yaw"], l["w"] / 2, l["d"] / 2, l["id"]))
    houses += [(b["x"], b["y"], b["yaw"], b["w"] / 2, b["d"] / 2, b["id"]) for b in d.get("blocks", [])]
    hx = np.array([h[:5] for h in houses], float).reshape(-1, 5)
    hc, hs = turn(hx[:, 2]) if len(hx) else (np.zeros(0), np.zeros(0))
    cells = collections.defaultdict(list)
    for i, h in enumerate(hx):
        r = math.hypot(h[3], h[4]) + 1.5
        for gx in range(int((h[0] - r) // 16), int((h[0] + r) // 16) + 1):
            for gy in range(int((h[1] - r) // 16), int((h[1] + r) // 16) + 1):
                cells[gx, gy].append(i)

    def house_at(x, y, slack=.3):
        for i in cells.get((int(x // 16), int(y // 16)), ()):
            dx, dy = x - hx[i, 0], y - hx[i, 1]
            if abs(dx * hc[i] + dy * hs[i]) <= hx[i, 3] + slack and abs(-dx * hs[i] + dy * hc[i]) <= hx[i, 4] + slack:
                return i
        return -1

    faces = [collections.Counter() for _ in houses]
    colour = [collections.Counter() for _ in houses]
    tones, wears = [[] for _ in houses], [[] for _ in houses]
    tops = [0.0] * len(houses)
    hurt = collections.defaultdict(list)
    aged = "wear" in d
    for name, rows in d["pieces"].items():
        base, _, finish = name.partition("@")
        if not (FACE.match(base) or WORN_PIECE.match(base)):
            continue
        high = book.get(base, {}).get("box", [0, 0, 0, 0, 0, 3])[5]
        for r in rows:
            c, s = math.cos(math.radians(r[3])), math.sin(math.radians(r[3]))
            i = house_at(r[0] - s * .5, r[1] + c * .5)
            if i < 0:
                continue
            if WORN_PIECE.match(base):
                hurt[i].append((base, r))
                continue
            tops[i] = max(tops[i], r[2] + high * r[8])
            if finish:
                colour[i][int(finish)] += 1
            if len(r) > 13:
                tones[i].append(r[12])
                wears[i].append(r[13])
            if r[2] > 1.0 or base.startswith(("FU_", "HG_")):
                if abs((r[3] - hx[i, 2] + 180) % 360 - 180) < 1:  # its street front
                    faces[i][base] += 1
    seen = [i for i in range(len(houses)) if sum(faces[i].values()) >= 3]
    n["houses"] = len(seen)
    main = {i: faces[i].most_common(1)[0] for i in seen}
    n["no_main_face_pct"] = round(100 * sum(main[i][1] < .45 * sum(faces[i].values()) for i in seen) / max(1, len(seen)), 1)
    tone = {i: float(np.mean(tones[i])) if tones[i] else .5 for i in seen}
    paint = {i: colour[i].most_common(1)[0][0] if colour[i] else -1 for i in seen}
    near = set()
    sset = set(seen)
    for i in seen:  # houses wall to wall: a step out of each corner lands in the next one
        for a, b in ((1, .2), (1, -.2), (-1, .2), (-1, -.2), (1, .9), (1, -.9), (-1, .9), (-1, -.9)):
            lx, ly = a * (hx[i, 3] + 1.2), b * hx[i, 4]
            j = house_at(hx[i, 0] + hc[i] * lx - hs[i] * ly, hx[i, 1] + hs[i] * lx + hc[i] * ly, .1)
            if j >= 0 and j != i and j in sset:
                near.add((min(i, j), max(i, j)))
    same_colour = {p for p in near if paint[p[0]] == paint[p[1]] and abs(tone[p[0]] - tone[p[1]]) < .12}
    same_top = {p for p in near if abs(tops[p[0]] - tops[p[1]]) < .5}

    def alike(i, j):
        a, b = faces[i], faces[j]
        return sum(min(a[k] / sum(a.values()), b[k] / sum(b.values())) for k in a) > .6
    same_face = {p for p in near if alike(*p)}
    pct = lambda k, of: round(100.0 * k / max(1, of), 1)
    n["neighbour_pairs"] = len(near)
    n["same_colour_pct"] = pct(len(same_colour), len(near))
    n["same_height_pct"] = pct(len(same_top), len(near))
    n["same_face_pct"] = pct(len(same_face), len(near))
    look = [p for p in near if (p in same_colour) + (p in same_top) + (p in same_face) >= 2]
    n["lookalike_pct"] = pct(len(look), len(near))

    # ---- walls with nothing on them: every side of a house that one can see, a metre a square
    full = collections.defaultdict(set)
    for name, rows in d["pieces"].items():
        base = name.partition("@")[0]
        if not ON_BARE.match(base):
            continue
        box = book.get(base, {}).get("box", [-.5, 0, 0, .5, 0, 3])
        for r in rows:
            c, s = math.cos(math.radians(r[3])), math.sin(math.radians(r[3]))
            i = house_at(r[0] - s * .6, r[1] + c * .6)
            if i < 0:
                continue
            side = round((r[3] - hx[i, 2]) / 90) % 4
            u = (r[0] - hx[i, 0]) * c + (r[1] - hx[i, 1]) * s + hx[i, 3 + side % 2]
            for a in range(int(math.floor(u + box[0] * r[6] + .2)), int(math.floor(u + box[3] * r[6] - .2)) + 1):
                for b in range(int(math.floor(r[2] + box[2] * r[8] + .2)), int(math.floor(r[2] + box[5] * r[8] - .2)) + 1):
                    full[i, side].add((a, b))
    bare = []
    far = [(l["x"], l["y"], *turn(l["yaw"]), l["w"], l["d"], 3.6 + 3 * (l["storeys"] - 1)) for l in d.get("lots", []) if l["kind"] == 3]

    def far_top(x, y):
        return max((h for fx, fy, c, s, w, t, h in far if abs(x - fx) < 40 and abs(y - fy) < 40 and -.1 < (x - fx) * c + (y - fy) * s < w + .1 and -.1 < -(x - fx) * s + (y - fy) * c < t + .1), default=0.0)
    grown = {b["id"] for b in d.get("blocks", [])}  # built of bays on every side (CityEstateTests), many of them round
    for i in [i for i in seen if houses[i][5] not in grown]:
        for side in range(4):
            c, s = turn(hx[i, 2] + 90 * side)
            wide, deep = int(hx[i, 3 + side % 2] * 2), hx[i, 4 - side % 2]
            beside = []
            for a in range(wide):
                u = a + .5 - hx[i, 3 + side % 2]
                x, y = hx[i, 0] + c * u + s * (deep + .9), hx[i, 1] + s * u - c * (deep + .9)
                j = house_at(x, y, .1)
                beside.append(far_top(x, y) if j < 0 or j == i else tops[j])
            run, on = [0] * (wide + 1), full.get((i, side), set())
            worst_ = 0
            for b in range(int(tops[i])):
                last = [0] * (wide + 1)
                for a in range(wide):
                    if b >= beside[a] and (a, b) not in on:
                        last[a + 1] = 1 + min(last[a], run[a], run[a + 1])
                run = last
                worst_ = max(worst_, max(run))
            if worst_ >= BARE:
                bare.append((worst_, houses[i][5], side))
    n["bare_walls"] = len(bare)
    n["_bare"] = sorted(bare, reverse=True)[:6]

    # ---- damage and signs
    n["patched_houses_pct"] = pct(sum(i in hurt for i in seen), len(seen))
    n["patches"] = sum(len(v) for v in hurt.values())
    twice = 0
    for v in hurt.values():
        kinds = collections.Counter(b for b, _ in v)
        twice += sum(k - 1 for k in kinds.values())
    n["patches_repeated_on_a_house"] = twice
    signs = [(base.partition("@")[0], int(r[10]), r) for base, rows in d["pieces"].items() if re.match(r"^(DX_BladeSign|RM_Sign)", base) for r in rows]
    n["signs"] = len(signs)
    n["signs_repeated_30m"] = sum(any(a[0] == b[0] and a[1] == b[1] and math.hypot(a[2][0] - b[2][0], a[2][1] - b[2][1]) < 30 for b in signs[:k]) for k, a in enumerate(signs))
    if aged:
        w = [float(np.mean(wears[i])) for i in seen if wears[i]]
        for level, lo, hi in (("well_kept", -1, .11), ("used", .11, .43), ("worn", .43, .8), ("damaged", .8, 9)):
            n[level + "_pct"] = pct(sum(lo <= v < hi for v in w), len(w))
        n["damaged_neighbours"] = sum(np.mean(wears[i]) > .8 and np.mean(wears[j]) > .8 for i, j in near if wears[i] and wears[j])

    # ---- boxes: what is in the way of what
    def gather(test, keep=lambda b, r: True, box=None):
        rows, boxes, names, ids = [], [], [], []
        for name, list_ in d["pieces"].items():
            base = name.partition("@")[0]
            if base not in book or not test(base):
                continue
            for k, r in enumerate(list_):
                if keep(base, r):
                    rows.append((r + [0, 0])[:14])
                    boxes.append(book[base]["box"] if box is None else box(base))
                    names.append(base)
                    ids.append(k)
        return Things(rows, boxes, names, ids)
    wall = gather(ON_WALL.match)
    over = gather(OVER_GLASS.match)
    # the clear glass of the facades
    rows, boxes, names = [], [], []
    for name, list_ in d["pieces"].items():
        base = name.partition("@")[0]
        for g in openings.get(base, ()):
            for r in list_:
                rows.append((r + [0, 0])[:14])
                boxes.append((g[0] + .06, -.7 if g[4] < .3 else g[4] - .7, g[1] + .06, g[2] - .06, .05 if g[4] < .3 else g[4], g[3] - .06))
                names.append(base)
    glass = Things(rows, boxes, names, [0] * len(rows))
    p = pairs(over, glass, 2.2)
    bad = p[hit(over, glass, p, .04)]
    covered = {int(i) for i, _ in bad}
    n["wall_things"] = len(wall)
    n["over_a_window"] = len(covered)
    p = pairs(wall, wall, 3.0, True)
    p = p[hit(wall, wall, p, .06)]
    pipe = re.compile("Pipe|Downpipe|Conduit")
    p = np.array([(i, j) for i, j in p if not (pipe.search(wall.name[i]) and pipe.search(wall.name[j]))]).reshape(-1, 2)
    n["wall_things_in_each_other"] = len(p)
    worst = collections.Counter(tuple(sorted((wall.name[i], wall.name[j]))) for i, j in p)
    worst_glass = collections.Counter((over.name[i], glass.name[j]) for i, j in bad)
    roof = gather(ON_ROOF.match, lambda b, r: r[2] > 4)
    p = pairs(roof, roof, 7.0, True)
    p = p[hit(roof, roof, p, .08)]
    n["roof_things"] = len(roof)
    n["roof_things_in_each_other"] = len(p)
    deck = gather(re.compile("^DX_Roof$").match)
    hang = 0
    if len(roof) and len(deck):
        q = pairs(roof, deck, 45.0)
        q = q[np.abs(roof.row[q[:, 0], 2] - deck.row[q[:, 1], 2]) < .35]
        held = np.zeros((len(roof), 4), bool)
        for k, (a, b) in enumerate(((1, 1), (1, -1), (-1, 1), (-1, -1))):
            i, j = q[:, 0], q[:, 1]
            cx = roof.x[i] + roof.c[i] * a * roof.hx[i] * .85 - roof.s[i] * b * roof.hy[i] * .85 - deck.x[j]
            cy = roof.y[i] + roof.s[i] * a * roof.hx[i] * .85 + roof.c[i] * b * roof.hy[i] * .85 - deck.y[j]
            ok = (np.abs(cx * deck.c[j] + cy * deck.s[j]) < deck.hx[j] + .1) & (np.abs(-cx * deck.s[j] + cy * deck.c[j]) < deck.hy[j] + .1)
            np.logical_or.at(held[:, k], i[ok], True)
        hang = int((~held.all(1)).sum())
    n["over_a_roofs_edge"] = hang
    part_of = re.compile("CC_Banner|AV_Median|DX_(PlankTable|MetalTable|Bar|HoldingCell|House|StallFrame)")  # sets that belong together
    solid = lambda b, r: not part_of.match(b) and r[2] < .6 and (book[b]["box"][5] - max(0, book[b]["box"][2])) * r[8] > .3
    ground = gather(lambda b: not NO_THING.match(b) and not ON_WALL.match(b), solid, foot.get)
    p = pairs(ground, ground, 8.0, True)
    p = p[hit(ground, ground, p, .08)]
    n["ground_things"] = len(ground)
    n["ground_things_in_each_other"] = len(p)
    worst_ground = collections.Counter(tuple(sorted((ground.name[i], ground.name[j]))) for i, j in p)
    # in a house's wall
    walk = {b["id"]: 0 for b in d.get("blocks", [])}
    inside = 0
    for i in range(len(ground)):
        h = house_at(ground.x[i], ground.y[i], -max(.15, 0))
        if h >= 0 and houses[h][5] not in walk:
            inside += not any(math.hypot(ground.x[i] - q["x"], ground.y[i] - q["y"]) < q["d"] + q["w"] for q in d.get("rooms", []))
    n["ground_things_in_a_house"] = inside
    # the air: on the ground's list but with nothing under them
    lost = gather(lambda b: not NO_THING.match(b) and not ON_WALL.match(b) and not ON_ROOF.match(b) and book[b]["box"][2] > -.05 and b.startswith(("RD_", "FU_", "ST_Stall", "ST_Seats", "AV_Car", "NC_Car_", "AV_Van", "DO_")), lambda b, r: .3 < r[2] < 3.0)
    n["maybe_floating"] = len(lost)

    # ---- doors
    rows, boxes, names = [], [], []
    for name, list_ in d["pieces"].items():
        base = name.partition("@")[0]
        if base in doors and not base.startswith("HG_FaceBay"):
            x, half = doors[base]
            half = min(half, .6)
            for r in list_:
                if r[2] < .5:
                    rows.append((r + [0, 0])[:14])
                    boxes.append((x - half, -1.3, .1, x + half, -.15, 1.9))
                    names.append(base)
    door = Things(rows, boxes, names, [0] * len(rows))
    block = gather(lambda b: not re.match(r"^(SM_|DX_(Pavement|Shell|Roof|Drain|Lot|Moss|Beam|Cloth|Entry|Shop|Shut|Tarp|Bulb|Paper|Basket)|RM_|CC_(Arcade|Post|Face)|ST_(Under|Face)|PA_(Under|Face)|FU_(Face|BrickOpen)|HG_(Face|Lawn|VerandaOpen)|DC_(Under|Face|Walk)|AV_(Gutter|Crossing|LaneMark)|SR_(MeterBank|SlabEdge|Pipe)|DX_PipeH|IS_|CT_|HW_|TC_|GB_Grass)", b),
                   lambda b, r: r[2] < 1.6 and r[2] + book[b]["box"][5] * r[8] > .35, foot.get)
    p = pairs(door, block, 7.0)
    p = p[hit(door, block, p, .12)]
    n["doors"] = len(door)
    n["doors_blocked"] = len({int(i) for i, _ in p})
    worst_door = collections.Counter((door.name[i], block.name[j]) for i, j in p)

    # ---- on foot: half a metre a square, whatever is in the way taken out, what hangs together with a street
    if len(door):
        from scipy import ndimage
        x0, y0 = door.x.min() - 30, door.y.min() - 30
        w, h = int((door.x.max() + 30 - x0) * 2) + 1, int((door.y.max() + 30 - y0) * 2) + 1
        free = np.ones((h, w), bool)

        def stamp(x, y, c, s, ax, ay, value):
            r = math.hypot(ax, ay)
            i0, i1 = max(0, int((x - r - x0) * 2)), min(w, int((x + r - x0) * 2) + 2)
            j0, j1 = max(0, int((y - r - y0) * 2)), min(h, int((y + r - y0) * 2) + 2)
            if i0 >= i1 or j0 >= j1:
                return
            gx, gy = np.meshgrid(np.arange(i0, i1) / 2 + x0 - x, np.arange(j0, j1) / 2 + y0 - y)
            free[j0:j1, i0:i1][(np.abs(gx * c + gy * s) <= ax) & (np.abs(-gx * s + gy * c) <= ay)] = value
        grand = {b["id"]: b for b in d.get("blocks", [])}
        for i, q in enumerate(hx):
            deep = 3.4 if houses[i][5] in grand else 0.0  # the covered walks round their feet
            stamp(q[0], q[1], hc[i], hs[i], q[3] - deep + .25, q[4] - deep + .25, False)
        for l in d.get("lots", []):
            if l["kind"] == 3:
                c, s = turn(l["yaw"])
                stamp(l["x"] + c * l["w"] / 2 - s * l["d"] / 2, l["y"] + s * l["w"] / 2 + c * l["d"] / 2, c, s, l["w"] / 2, l["d"] / 2, False)
        for i in range(len(block)):
            if block.z1[i] - block.z0[i] < 60 and not block.name[i].startswith(("DX_Tower", "CC_Far")):
                stamp(block.x[i], block.y[i], block.c[i], block.s[i], block.hx[i] + .2, block.hy[i] + .2, False)
        from PIL import Image, ImageDraw
        wet = Image.new("1", (w, h))
        for ring in d.get("water", []):
            ImageDraw.Draw(wet).polygon([((x - x0) * 2, (y - y0) * 2) for x, y in ring], fill=1)
        dry = ~np.array(wet)
        if os.environ.get('SENSE_PNG'):
            Image.fromarray(((free&dry)*255).astype('uint8')).save(os.environ['SENSE_PNG'])
        n["houses_in_water"] = 0
        for l in [l for l in d["lots"] if l["kind"] not in (3, 5)] + d.get("blocks", []):
            c, s = math.cos(math.radians(l["yaw"])), math.sin(math.radians(l["yaw"]))
            mid = l in d.get("blocks", [])
            us = [l["w"] * (k / 6 - (.5 if mid else 0)) for k in range(7)]
            vs = [l["d"] * (k / 6 - (.5 if mid else 0)) for k in range(7)]
            at = [(int((l["x"] + u * c - v * s - x0) * 2), int((l["y"] + u * s + v * c - y0) * 2)) for u in us for v in vs]
            n["houses_in_water"] += sum(0 <= i < w and 0 <= j < h and not dry[j, i] for i, j in at) > 2  # the water is drawn in strips up to 8 m wide
        label, _ = ndimage.label(free & dry, np.ones((3, 3)))
        on = set()  # every piece of ground that hangs together with a street
        for q in d.get("ribbons", []):
            for (ax, ay), (bx, by) in zip(q["points"], q["points"][1:]) if q["material"] != "WATER" else ():
                for k in range(int(math.hypot(bx - ax, by - ay)) + 1):
                    u = min(1.0, k / max(1.0, math.hypot(bx - ax, by - ay)))
                    gx, gy = int((ax + (bx - ax) * u - x0) * 2), int((ay + (by - ay) * u - y0) * 2)
                    if 0 <= gx < w and 0 <= gy < h:
                        on.add(int(label[gy, gx]))
        for r in d["pieces"].get("DX_Pavement", ()):  # a street may belong to the district next door, its pavement is here
            f = (math.cos(math.radians(r[3])), math.sin(math.radians(r[3])))
            gx, gy = int((r[0] - f[1] * .8 - x0) * 2), int((r[1] + f[0] * .8 - y0) * 2)
            if 0 <= gx < w and 0 <= gy < h:
                on.add(int(label[gy, gx]))
        ways = ndimage.binary_dilation(np.isin(label, list(on - {0})), iterations=2)
        gi, gj = ((door.x - x0) * 2).astype(int), ((door.y - y0) * 2).astype(int)
        shut = ~ways[gj, gi]
        n["doors_no_way_to"] = int(shut.sum())
        n["_shut_at"] = [(round(float(door.x[i]), 1), round(float(door.y[i]), 1), round(float(door.row[i, 3]))) for i in np.nonzero(shut)[0][::max(1, int(shut.sum()) // 12)]]
        n["_shut"] = collections.Counter(door.name[i] for i in np.nonzero(shut)[0]).most_common(6)
    n["_look"] = [(houses[i][5], houses[j][5]) for i, j in look[:4]]
    n["_wall"], n["_glass"], n["_ground"], n["_door"] = worst.most_common(9), worst_glass.most_common(9), worst_ground.most_common(12), worst_door.most_common(9)
    n["_roof"] = collections.Counter(tuple(sorted((roof.name[i], roof.name[j]))) for i, j in (pairs(roof, roof, 7.0, True)[hit(roof, roof, pairs(roof, roof, 7.0, True), .08)] if len(roof) else [])).most_common(6)
    return n


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("files", nargs="+")
    a.add_argument("--json")
    a.add_argument("--worst", action="store_true", help="also name what each fault is made of")
    a = a.parse_args()
    with concurrent.futures.ProcessPoolExecutor(4) as pool:
        got = list(pool.map(judge, sorted(a.files, key=os.path.getsize, reverse=True)))
    keys = [k for k in got[0] if k != "district" and not k.startswith("_")]
    print("%-30s" % "" + "".join("%12s" % g["district"][:11] for g in got) + "%12s" % "city")
    for k in keys:
        v = [g.get(k, 0) for g in got]
        if k.endswith("_pct"):
            weight = [g["houses"] if "neighbour" not in k and k[:4] not in ("same", "look") else g["neighbour_pairs"] for g in got]
            total = round(sum(x * w for x, w in zip(v, weight)) / max(1, sum(weight)), 1)
        else:
            total = sum(v)
        print("%-30s" % k + "".join("%12s" % x for x in v) + "%12s" % total)
    if a.worst:
        for g in got:
            for k in g:
                if k.startswith("_") and g[k]:
                    print(g["district"], k, g[k])
    if a.json:
        json.dump(got, open(a.json, "w"), indent=1, default=str)
    return 0


if __name__ == "__main__":
    sys.exit(main())
